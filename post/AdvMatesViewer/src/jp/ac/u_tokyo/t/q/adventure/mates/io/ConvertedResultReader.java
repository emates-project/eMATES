package jp.ac.u_tokyo.t.q.adventure.mates.io;

import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.nio.charset.Charset;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.function.BooleanSupplier;
import java.util.function.Consumer;
import java.util.logging.Logger;

import jp.ac.u_tokyo.t.q.adventure.mates.model.TrafficModel;
import jp.ac.u_tokyo.t.q.adventure.mates.model.VehicleFamily;
import jp.ac.u_tokyo.t.q.adventure.mates.model.VehicleFamilyId;

import static jp.ac.u_tokyo.t.q.adventure.mates.io.TimeLineConverter.*;

public class ConvertedResultReader {
  private static final Logger LOG = Logger.getLogger(ConvertedResultReader.class.getName());
  private final Path path;
  private final TrafficModel model;
  private volatile boolean canceled;

  public ConvertedResultReader(File dir, TrafficModel model) {
    path = dir.toPath().resolve(FILENAME_RESULT_OF_TIME_LINE);
    this.model = model;
  }

  public void cancel() {
    canceled = true;
  }

  public boolean read() {
    return parse(path, model, () -> canceled);
  }

  // Use the same grammar before publication, without retaining a second dataset.
  static boolean validate(Path file, BooleanSupplier canceled) {
    return parse(file, null, canceled);
  }

  private static boolean parse(Path file, TrafficModel target, BooleanSupplier canceled) {
    Consumer<TrafficModel> vehicles;
    Consumer<TrafficModel> signals;
    try (BufferedReader reader = Files.newBufferedReader(file, Charset.defaultCharset())) {
      Input in = new Input(reader, Files.size(file), canceled, target != null);
      try {
        vehicles = in.vehicles();
        signals = in.signals();
        if (in.next() != null) throw new IOException("unexpected trailing data");
      } catch (IOException | IllegalArgumentException e) {
        if (!canceled.getAsBoolean()) LOG.warning(file + " line " + in.line + " (" + e + ")");
        return false;
      }
    } catch (IOException e) {
      LOG.warning("Could not read " + file + " (" + e + ")");
      return false;
    }
    // Wait for both sections, EOF and successful close before touching the model.
    if (canceled.getAsBoolean()) return false;
    if (target != null) {
      vehicles.accept(target);
      signals.accept(target);
    }
    return true;
  }

  private static class Input {
    private final BufferedReader reader;
    private final long bytes;
    private final BooleanSupplier canceled;
    private final boolean retain;
    private int line;

    Input(BufferedReader reader, long bytes, BooleanSupplier canceled, boolean retain) {
      this.reader = reader;
      this.bytes = bytes;
      this.canceled = canceled;
      this.retain = retain;
    }

    String next() throws IOException {
      while (!canceled.getAsBoolean()) {
        String value = reader.readLine();
        line++;
        if (value == null) return null;
        if (!value.trim().isEmpty()) return value.trim();
      }
      throw new IOException("canceled");
    }

    String field(String key) throws IOException {
      String value = next();
      String prefix = key + "=";
      if (value == null || !value.startsWith(prefix) || value.substring(prefix.length()).trim().isEmpty()) {
        throw new IOException("expected " + prefix + "value");
      }
      return value.substring(prefix.length()).trim();
    }

    int count(String key, int minBytes) throws IOException {
      int n = Integer.parseInt(field(key));
      // Reject impossible counts before allocating arrays from a header.
      if (n < 0 || n > bytes / minBytes) throw new IOException("invalid " + key + " count " + n);
      return n;
    }

    int frame(int step, String key, int minBytes) throws IOException {
      if (Integer.parseInt(field(LABEL_STEP_NUMBER)) != step) {
        throw new IOException("expected step " + step);
      }
      field(LABEL_FILE_NAME);
      return count(key, minBytes);
    }

    String[] row(int width) throws IOException {
      String value = next();
      if (value == null) throw new IOException("incomplete frame");
      String[] fields = value.split(",", -1);
      if (fields.length != width) throw new IOException("expected " + width + " fields");
      for (int i = 0; i < width; i++) fields[i] = fields[i].trim();
      return fields;
    }

    Consumer<TrafficModel> vehicles() throws IOException {
      int steps = count(LABEL_NUM_VEHICLE_FILES, 20);
      int size = retain ? steps : 0;
      int[] counts = new int[size];
      int[][] ids = new int[size][], intersections = new int[size][], roads = new int[size][];
      long[][] types = new long[size][];
      VehicleFamily[][] families = new VehicleFamily[size][];
      // x, y, z, yaw, pitch, speed, acceleration (the seven floating-point columns).
      float[][][] values = new float[7][size][];
      for (int i = 0; i < steps; i++) {
        int n = frame(i, LABEL_NUM_VEHICLES, 21);
        if (retain) {
          counts[i] = n;
          ids[i] = new int[n];
          types[i] = new long[n];
          families[i] = new VehicleFamily[n];
          for (float[][] column : values) column[i] = new float[n];
          intersections[i] = new int[n];
          roads[i] = new int[n];
        }
        for (int j = 0; j < n; j++) {
          String[] fields = row(11);
          int id = Integer.parseInt(fields[0]);
          long type = VehicleFamilyId.parse(fields[1]);
          for (int k = 0; k < values.length; k++) {
            float value = Float.parseFloat(fields[k + 2]);
            if (!Float.isFinite(value)) throw new IOException("non-finite vehicle value");
            if (retain) values[k][i][j] = value;
          }
          int intersection = Integer.parseInt(fields[9]);
          int road = Integer.parseInt(fields[10]);
          if (retain) {
            ids[i][j] = id;
            types[i][j] = type;
            families[i][j] = VehicleFamily.getVehicleFamily(type);
            intersections[i][j] = intersection;
            roads[i][j] = road;
          }
        }
      }
      return model -> model.setTrafficData(steps, counts, ids, types, families, values[0], values[1],
          values[2], values[3], values[4], values[5], values[6], intersections, roads);
    }

    Consumer<TrafficModel> signals() throws IOException {
      int steps = count(LABEL_NUM_SIGNAL_FILES, 20);
      int size = retain ? steps : 0;
      int[] counts = new int[size];
      int[][] from = new int[size][], to = new int[size][], states = new int[size][];
      for (int i = 0; i < steps; i++) {
        int n = frame(i, LABEL_NUM_SIGNALS, 5);
        if (retain) {
          counts[i] = n;
          from[i] = new int[n];
          to[i] = new int[n];
          states[i] = new int[n];
        }
        for (int j = 0; j < n; j++) {
          String[] fields = row(3);
          int source = Integer.parseInt(fields[0]);
          int destination = Integer.parseInt(fields[1]);
          int state = Integer.parseInt(fields[2]);
          if (retain) {
            from[i][j] = source;
            to[i][j] = destination;
            states[i][j] = state;
          }
        }
      }
      return model -> model.setSignalData(steps, counts, from, to, states);
    }
  }
}
