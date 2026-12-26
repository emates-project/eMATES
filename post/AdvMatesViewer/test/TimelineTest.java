package jp.ac.u_tokyo.t.q.adventure.mates.io;

import java.io.BufferedWriter;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.logging.Handler;
import java.util.logging.LogRecord;
import java.util.logging.Logger;
import java.util.stream.Stream;
import java.util.zip.GZIPOutputStream;
import jp.ac.u_tokyo.t.q.adventure.mates.model.TrafficModel;
import jp.ac.u_tokyo.t.q.adventure.mates.model.TrafficParameters;
import jp.ac.u_tokyo.t.q.adventure.mates.model.VehicleFamily;

public class TimelineTest {
  private static final String VEHICLE = "000000,20,-140.671,3.5,0,270,0,4.86436,2.16336,NULL,000000000001\n";
  private static final String SIGNAL = "000002000001,9\n";
  private static final byte[] ORIGINAL = ("nVehicleFiles=1\nstep=0\nfile=000_000_2800.txt.gz\nnVehicles=1\n"
      + "0,20,0,0,0,0,0,0,0,-1,1\nnSignalFiles=1\nstep=0\nfile=000_000_2800.txt.gz\nnSignals=1\n1,2,9\n")
      .getBytes(StandardCharsets.US_ASCII);
  private final Path root, car, signal, output;

  TimelineTest(Path root) throws IOException {
    this.root = Files.createDirectories(root);
    car = root.resolve("result/timeline/vehicle/000/000/2800.txt.gz");
    signal = root.resolve("result/timeline/signal/000/000/2800.txt.gz");
    output = root.resolve(TimeLineConverter.FILENAME_RESULT_OF_TIME_LINE);
    gzip(car, VEHICLE);
    gzip(signal, SIGNAL);
  }

  static void gzip(Path file, String input) throws IOException {
    Files.createDirectories(file.getParent());
    try (GZIPOutputStream stream = new GZIPOutputStream(Files.newOutputStream(file))) {
      stream.write(input.getBytes(StandardCharsets.US_ASCII));
    }
  }

  static void check(boolean value, String message) {
    if (!value) throw new AssertionError(message);
  }

  private void failed(TimeLineConverter converter, String name) throws IOException {
    for (boolean existing : new boolean[] {true, false}) {
      if (existing) Files.write(output, ORIGINAL);
      else Files.deleteIfExists(output);
      check(!converter.convert(), name + " must fail");
      check(existing ? Arrays.equals(ORIGINAL, Files.readAllBytes(output)) : !Files.exists(output),
          name + " changed the destination");
      try (Stream<Path> files = Files.list(root)) {
        check(files.allMatch(p -> p.equals(output) || p.equals(root.resolve("result"))),
            name + " left a temporary file");
      }
    }
  }

  private void testPublication() throws Exception {
    TimeLineConverter converter = new TimeLineConverter(root.toFile());
    gzip(car, "invalid\n");
    failed(converter, "bad vehicle");
    gzip(car, VEHICLE);
    Files.writeString(signal, "bad gzip");
    failed(converter, "bad signal");
    gzip(signal, SIGNAL);

    Logger log = Logger.getLogger(TimeLineConverter.class.getName());
    Handler cancel = new Handler() {
      public void publish(LogRecord record) {
        if ("Start converting signal result.".equals(record.getMessage())) converter.cancel();
      }
      public void flush() {}
      public void close() {}
    };
    log.addHandler(cancel);
    try {
      failed(converter, "cancel");
    } finally {
      log.removeHandler(cancel);
    }

    for (String fault : new String[] {"write", "close", "empty"}) {
      failed(new TimeLineConverter(root.toFile()) {
        @Override BufferedWriter openWriter(Path path) throws IOException {
          return new BufferedWriter(super.openWriter(path)) {
            @Override public void write(String text, int offset, int size) throws IOException {
              if (fault.equals("write")) throw new IOException("test write failure");
              if (!fault.equals("empty")) super.write(text, offset, size);
            }
            @Override public void close() throws IOException {
              super.close();
              if (fault.equals("close")) throw new IOException("test close failure");
            }
          };
        }
      }, fault);
    }
    Files.write(output, ORIGINAL);
    check(converter.convert(), "valid replacement");
    String data = Files.readString(output);
    check(data.contains("0,20,-140.671,") && data.contains("1,2,9"), "missing records");
  }

  static class RecordedModel extends TrafficModel {
    int signalWrites;
    int[][] signals;

    RecordedModel() { super(new TrafficParameters()); }

    @Override public void setSignalData(int steps, int[] counts, int[][] from, int[][] to, int[][] state) {
      signalWrites++;
      signals = state;
    }
  }

  private void testThresholds() throws IOException {
    // Vary the lengths of a few vehicle IDs to hit the exact block boundaries.
    String nl = System.lineSeparator();
    String row = "0,20,-140.671,3.5,0.0,270.0,0.0,4.86436,2.16336,-1,0" + nl;
    for (int size : new int[] {999999, 1000000, 1000001}) {
      int count = size / row.length();
      String header = String.join(nl, "nVehicleFiles=1", "", "step=0",
          "file=000_000_2800.txt.gz", "nVehicles=" + count, "");
      count = (size - header.length() - nl.length()) / row.length();
      int extra = size - header.length() - nl.length() - count * row.length();
      gzip(car, VEHICLE.replace("000000,", "10,").repeat(extra) + VEHICLE.repeat(count - extra));
      check(new TimeLineConverter(root.toFile()).convert(), "threshold conversion");
      check(Files.readString(output).indexOf("nSignalFiles=") == size, "block length " + size);
      RecordedModel model = new RecordedModel();
      check(new ConvertedResultReader(root.toFile(), model).read(), "reload " + size);
      check(model.getNumVehicles()[0] == count && model.signalWrites == 1
          && model.signals[0][0] == 9, "reloaded counts or signal " + size);
      for (int i = 0; i < count; i++) {
        check(model.getVehicleID()[0][i] == (i < extra ? 10 : 0)
            && model.getVehiclePositionX()[0][i] == -140.671f, "reloaded vehicle " + i);
      }
    }
    gzip(car, VEHICLE);
  }

  private void testBoundary() throws IOException {
    TimeLineConverter converter = new TimeLineConverter(root.toFile());
    // Empty frame, small buffer, and a partial tail after the 1,000,000-character flush.
    for (int count : new int[] {0, 1, 25001}) {
      gzip(car, VEHICLE.repeat(count));
      check(converter.convert(), "cannot convert " + count + " vehicles");
      java.util.List<String> rows = Files.readAllLines(output);
      rows.removeIf(String::isEmpty);
      check(rows.size() == count + 9, "unexpected row count for " + count);
      check(rows.get(0).equals("nVehicleFiles=1") && rows.get(3).equals("nVehicles=" + count),
          "vehicle block header");
      for (int i = 0; i < count; i++) {
        check(rows.get(4 + i).equals("0,20,-140.671,3.5,0.0,270.0,0.0,4.86436,2.16336,-1,0"),
            "vehicle row " + i);
      }
      check(rows.subList(count + 4, rows.size()).equals(java.util.List.of(
          "nSignalFiles=1", "step=0", "file=000_000_2800.txt.gz", "nSignals=1", "1,2,9")),
          "unexpected signal boundary");
    }
    gzip(car, VEHICLE);
  }

  public static void main(String[] args) throws Exception {
    VehicleFamily.loadDefault();
    TimelineTest t = new TimelineTest(Path.of(args[0], "sample run"));
    t.testPublication();
    t.testBoundary();
    t.testThresholds();
  }
}
