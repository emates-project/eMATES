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
import jp.ac.u_tokyo.t.q.adventure.mates.model.VehicleFamilyId;
import jp.ac.u_tokyo.t.q.adventure.mates.control.IOControl;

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

    for (String fault : new String[] {"write", "close", "empty", "truncated"}) {
      failed(new TimeLineConverter(root.toFile()) {
        @Override BufferedWriter openWriter(Path path) throws IOException {
          return new BufferedWriter(super.openWriter(path)) {
            @Override public void write(String text, int offset, int size) throws IOException {
              if (fault.equals("write")) throw new IOException("test write failure");
              if (fault.equals("truncated") && text.startsWith("nSignalFiles=")) {
                String header = "nSignalFiles=1\n";
                super.write(header, 0, header.length());
              } else if (!fault.equals("empty")) {
                super.write(text, offset, size);
              }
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

  private static final String[] TYPES = {"20", "2-0", "2-10", "3-0", "2-1", "8-1", "999-3", "5-0"};

  private void checkMixedTypes() {
    TrafficModel model = new IOControl().load(root.toFile());
    check(model != null && model.getNumVehicles()[0] == TYPES.length, "mixed vehicle load");
    long[] keys = model.getVehicleFamilyID()[0];
    VehicleFamily[] types = model.getVehicleFamily()[0];
    for (int i = 0; i < TYPES.length; i++) {
      check(model.getVehicleID()[0][i] == i && keys[i] == VehicleFamilyId.parse(TYPES[i]), TYPES[i]);
      check(types[i].getShapeConnectivity() != null, "shape for " + TYPES[i]);
    }
    check(types[0] == types[1] && types[2] != types[3], "legacy alias or model collision");
    check(types[2].getLength() == 6 && types[3].getLength() == 7, "mixed dimensions");
    check(types[5].getColorForBody()[2] == 0.6f, "articulated EV color");
    check(types[6] == VehicleFamily.getDefaultVehicleFamily(), "unknown type fallback");
  }

  private void testTypes() throws IOException {
    for (String id : new String[] {"0", "20", "2-0", "2-10", "3-0", "8-1", "999-3", "2-4294967295"}) {
      long key = VehicleFamilyId.parse(id);
      check(VehicleFamilyId.parse(VehicleFamilyId.format(key)) == key, "display " + id);
      check(VehicleFamilyId.parse(VehicleFamilyId.toTimeline(key)) == key, "storage " + id);
    }
    for (String id : new String[] {"", "-1", "2-", "2--1", "2-1-2", "2-4294967296", "2-1x"}) {
      try {
        VehicleFamilyId.parse(id);
        throw new AssertionError("accepted bad ID " + id);
      } catch (NumberFormatException expected) {
        // Invalid IDs must not be silently mapped to an existing type.
      }
    }
    StringBuilder records = new StringBuilder();
    for (int i = 0; i < TYPES.length; i++) {
      records.append(VEHICLE.replace("000000,20,", i + "," + TYPES[i] + ","));
    }
    gzip(car, records.toString());
    Files.writeString(root.resolve("vehicleFamily.txt"), "2-10,6,2,3,2000,3,-5,1,0,0\n  \n # Comment\n"
        + "30,7,2,3,1,2000,3,-5,0,1,0\n8-1,5,2,3,1,1100,3,-4,0,1,0.6,55,2.2,0.3,0.01,0.9,8\n");
    checkMixedTypes();
    check(new TimeLineConverter(root.toFile()).convert(), "convert mixed types");
    String converted = Files.readString(output);
    check(converted.contains("1,20,-140.671,") && converted.contains("2,2-10,-140.671,"),
        "ambiguous converted ID");
    checkMixedTypes();
  }

  private void testInvalidResults() throws IOException {
    String good = new String(ORIGINAL, StandardCharsets.US_ASCII);
    String vehicles = good.substring(0, good.indexOf("nSignalFiles="));
    String signals = good.substring(vehicles.length());
    RecordedModel model = new RecordedModel();
    Files.writeString(output, good);
    check(new ConvertedResultReader(root.toFile(), model).read(), "legacy file with no blank lines");
    int[][] before = model.getVehicleID();
    for (String bad : new String[] {
        "", "unknown\n", vehicles, signals, vehicles + good, good + signals, good + "extra\n",
        good.replace("step=0", "step=2"), good.replace("file=000_000_2800.txt.gz", "file="),
        good.replace("nVehicleFiles=1", "nVehicleFiles=2147483647"),
        good.replace("nVehicles=1", "nVehicles=-1"), good.replace("nVehicles=1", "nVehicles=2"),
        good.replace("nSignals=1", "nSignals=2"), good.replace("nSignalFiles=1", "nSignalFiles=0"),
        good.replace("1,2,9", "1,2"), good.replace("1,2,9", ""), good.replace("1,2,9", "1,2,9,0"),
        good.replace("0,20,0", "0,20,NaN"), good.replace("0,20,0", "0,2-,0")}) {
      Files.writeString(output, bad);
      check(!new ConvertedResultReader(root.toFile(), model).read(), "accepted invalid data " + bad);
      check(model.getVehicleID() == before && model.signalWrites == 1, "partial model update");
    }
    Files.writeString(output, good);
    ConvertedResultReader canceled = new ConvertedResultReader(root.toFile(), model);
    canceled.cancel();
    check(!canceled.read() && model.getVehicleID() == before && model.signalWrites == 1, "canceled load");

    String zero = "nVehicleFiles=1\nstep=0\nfile=v\nnVehicles=0\n\n"
        + "nSignalFiles=1\nstep=0\nfile=s\nnSignals=0\n";
    Files.writeString(output, zero);
    check(new ConvertedResultReader(root.toFile(), model).read(), "explicit empty frame");
    check(model.getNumVehicles()[0] == 0 && model.signals[0].length == 0, "empty counts");
  }

  private void testRecovery() throws IOException {
    String partial = "nVehicleFiles=0\n";
    Files.writeString(output, partial);
    checkMixedTypes();
    check(Files.readString(output).equals(partial), "fallback modified the file");
    Files.writeString(signal, "broken gzip");
    check(new IOControl().load(root.toFile()) == null, "fallback succeeded without signal input");
  }

  public static void main(String[] args) throws Exception {
    VehicleFamily.loadDefault();
    TimelineTest t = new TimelineTest(Path.of(args[0], "sample run"));
    t.testPublication();
    t.testBoundary();
    t.testThresholds();
    t.testInvalidResults();
    TimelineTest mixed = new TimelineTest(Path.of(args[0], "Data1"));
    mixed.testTypes();
    mixed.testRecovery();
  }
}
