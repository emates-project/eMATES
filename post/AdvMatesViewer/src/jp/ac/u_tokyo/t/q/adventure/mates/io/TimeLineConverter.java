package jp.ac.u_tokyo.t.q.adventure.mates.io;

import java.io.BufferedWriter;
import java.io.File;
import java.io.BufferedReader;
import java.nio.charset.Charset;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.io.IOException;
import java.util.logging.Logger;

import jp.ac.u_tokyo.t.q.adventure.mates.model.TrafficParameters;
import jp.ac.u_tokyo.t.q.adventure.mates.model.VehicleFamilyId;
import jp.ac.u_tokyo.t.q.adventure.mates.util.Common;

public class TimeLineConverter {
  //@formatter:off
  public static final String FILENAME_RESULT_OF_TIME_LINE  = "resultTimeLine.rtl";
  
  public static final String LABEL_NUM_VEHICLE_FILES       = "nVehicleFiles";
  public static final String LABEL_NUM_VEHICLES            = "nVehicles";
  public static final String LABEL_NUM_SIGNAL_FILES        = "nSignalFiles";
  public static final String LABEL_NUM_SIGNALS             = "nSignals";
  public static final String LABEL_STEP_NUMBER             = "step";
  public static final String LABEL_FILE_NAME               = "file";
  
  /**
   * ファイル保存用のStringBufferの長さがこの値を超えたらファイルに書き込む
   * 
   */
  private static final int   THRESHOLD_TO_SAVE             = 1000000;
  //@formatter:on
  
  /**
   * ログハンドリングクラス
   */
  private Logger _logger;
  
  private volatile boolean _isCanceled;
  
  private File _dir;
  
  private StringBuffer _buffer;
  
  public TimeLineConverter(File dir) {
    _logger = Logger.getLogger(TimeLineConverter.class.getName());
    _logger.setLevel(Common.GLOBAL_LOG_LEVEL);
    
    _isCanceled = false;
    
    _dir = dir;
    
    _buffer = new StringBuffer();
  }
  
  public synchronized void cancel() {
    _isCanceled = true;
  }
  
  public boolean convert() {
    _isCanceled = false;
    _buffer.setLength(0);
    Path output = _dir.toPath().resolve(FILENAME_RESULT_OF_TIME_LINE);
    Path pending = null;
    try {
      pending = Files.createTempFile(_dir.toPath(), FILENAME_RESULT_OF_TIME_LINE + ".", ".tmp");
      TrafficParameters parameters = new TrafficParameters();
      try (BufferedWriter writer = openWriter(pending)) {
        if (!loadVehicleResult(_dir, writer, parameters) || _isCanceled
            || !loadSignalResult(_dir, writer, parameters)) {
          return false;
        }
      }

      // Do not publish a truncated or empty result, even if close succeeded.
      if (_isCanceled || !hasBothSections(pending)) return false;
      synchronized (this) {
        if (_isCanceled) return false;
        // No delete/copy fallback if this filesystem cannot replace atomically.
        Files.move(pending, output, StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING);
        pending = null;
      }
      return true;
    } catch (IOException | RuntimeException e) {
      _logger.warning("Could not convert " + output + " (" + e + ")");
      return false;
    } finally {
      if (pending != null) {
        try {
          Files.deleteIfExists(pending);
        } catch (IOException e) {
          _logger.warning("Could not remove " + pending + " (" + e + ")");
        }
      }
    }
  }

  BufferedWriter openWriter(Path path) throws IOException {
    return Files.newBufferedWriter(path, Charset.defaultCharset());
  }

  private boolean hasBothSections(Path path) throws IOException {
    try (BufferedReader reader = Files.newBufferedReader(path, Charset.defaultCharset())) {
      String line = reader.readLine();
      if (line == null || !line.startsWith(LABEL_NUM_VEHICLE_FILES + Common.EQUAL)) return false;
      while (!_isCanceled && (line = reader.readLine()) != null) {
        if (line.startsWith(LABEL_NUM_SIGNAL_FILES + Common.EQUAL)) return true;
      }
    }
    return false;
  }

  private boolean loadVehicleResult(File dir, BufferedWriter bw, TrafficParameters trafficParameters)
      throws IOException {
    boolean isSuccess = true;
    
    _logger.info("Start converting vehicle result.");
    
    String dirNameResultVehicle = trafficParameters.getDirectoryNameOfResultVehicle();
    File dirVehicle = new File(dir, dirNameResultVehicle);
    //File dirResult = new File(dir, "result");
    //File dirTimeLine = new File(dirResult, "timeline");
    //File dirVehicle = new File(dirTimeLine, "vehicle");
    
    File[] files1 = dirVehicle.listFiles();
    
    if (files1 == null) {
      isSuccess = false;
    } else {
      int countFiles = 0;
      for (int i = 0; i < files1.length; i++) {
        File[] files2 = files1[i].listFiles();
        if (files2 != null) {
          for (int j = 0; j < files2.length; j++) {
            File[] files3 = files2[j].listFiles();
            if (files3 != null) {
              for (int k = 0; k < files3.length; k++) {
                countFiles++;
              }
            }
          }
        }
      }
      
      int nFiles = countFiles;
      append(_buffer, bw, LABEL_NUM_VEHICLE_FILES + Common.EQUAL + nFiles + Common.EOL);
      
      countFiles = 0;
      for (int i = 0; i < files1.length; i++) {
        String name1 = files1[i].getName();
        File[] files2 = files1[i].listFiles();
        if (files2 == null) {
          isSuccess = false;
          break;
        } else {
          for (int j = 0; j < files2.length; j++) {
            String name2 = files2[j].getName();
            File[] files3 = files2[j].listFiles();
            if (files3 == null) {
              isSuccess = false;
              break;
            } else {
              for (int k = 0; k < files3.length; k++) {
                if (_isCanceled) {
                  isSuccess = false;
                  break;
                }
                String name3 = files3[k].getName();
                VehicleResultReader reader = new VehicleResultReader(files3[k]);
                reader.read();
                boolean tmpisSuccess = reader.isSuccess();
                if (tmpisSuccess) {
                  int nVehicles = reader.getNumVehicles();
                  int[] vehicleID = reader.getVehicleID();
                  long[] vehicleFamilyID = reader.getVehicleFamilyID();
                  float[] vehiclePositionX = reader.getVehiclePositionX();
                  float[] vehiclePositionY = reader.getVehiclePositionY();
                  float[] vehiclePositionZ = reader.getVehiclePositionZ();
                  float[] vehicleAngleXY = reader.getVehicleAngleXY();
                  float[] vehicleAngleZ = reader.getVehicleAngleZ();
                  float[] vehicleVelocity = reader.getVehicleVelocity();
                  float[] vehicleAcceleration = reader.getVehicleAcceleration();
                  int[] vehicleIntersectionID = reader.getVehicleIntersectionID();
                  int[] vehicleRoadID = reader.getVehicleRoadID();
                  
                  append(_buffer, bw, Common.EOL);
                  append(_buffer, bw, LABEL_STEP_NUMBER + Common.EQUAL + countFiles + Common.EOL);
                  append(_buffer, bw, LABEL_FILE_NAME + Common.EQUAL + name1 + "_" + name2 + "_" + name3 + Common.EOL);
                  append(_buffer, bw, LABEL_NUM_VEHICLES + Common.EQUAL + nVehicles + Common.EOL);
                  
                  for (int m = 0; m < nVehicles; m++) {
                    append(_buffer, bw, vehicleID[m] + Common.COMMA);
                    append(_buffer, bw, VehicleFamilyId.toTimeline(vehicleFamilyID[m]) + Common.COMMA);
                    append(_buffer, bw, vehiclePositionX[m] + Common.COMMA);
                    append(_buffer, bw, vehiclePositionY[m] + Common.COMMA);
                    append(_buffer, bw, vehiclePositionZ[m] + Common.COMMA);
                    append(_buffer, bw, vehicleAngleXY[m] + Common.COMMA);
                    append(_buffer, bw, vehicleAngleZ[m] + Common.COMMA);
                    append(_buffer, bw, vehicleVelocity[m] + Common.COMMA);
                    append(_buffer, bw, vehicleAcceleration[m] + Common.COMMA);
                    append(_buffer, bw, vehicleIntersectionID[m] + Common.COMMA);
                    append(_buffer, bw, vehicleRoadID[m] + Common.EOL);
                  }
                  countFiles++;
                } else {
                  isSuccess = false;
                  break;
                }
              }
            }
            if (isSuccess == false) {
              break;
            }
          }
        }
        if (isSuccess == false) {
          break;
        }
      }
      append(_buffer, bw, Common.EOL);

      if (countFiles != nFiles) isSuccess = false;
      if (isSuccess) flushBuffer(_buffer, bw);
    }
    
    _logger.info("Finish converting vehicle result.");
    
    return isSuccess;
  }
  
  private boolean loadSignalResult(File dir, BufferedWriter bw, TrafficParameters trafficParameters) throws IOException {
    boolean isSuccess = true;
    
    _logger.info("Start converting signal result.");
    
    String dirNameResultSignal = trafficParameters.getDirectoryNameOfResultSignal();
    File dirSignal = new File(dir, dirNameResultSignal);
    //File dirResult = new File(dir, "result");
    //File dirTimeLine = new File(dirResult, "timeline");
    //File dirVehicle = new File(dirTimeLine, "vehicle");
    
    File[] files1 = dirSignal.listFiles();
    
    if (files1 == null) {
      isSuccess = false;
    } else {
      int countFiles = 0;
      for (int i = 0; i < files1.length; i++) {
        File[] files2 = files1[i].listFiles();
        if (files2 != null) {
          for (int j = 0; j < files2.length; j++) {
            File[] files3 = files2[j].listFiles();
            if (files3 != null) {
              for (int k = 0; k < files3.length; k++) {
                countFiles++;
              }
            }
          }
        }
      }
      
      int nFiles = countFiles;
      append(_buffer, bw, LABEL_NUM_SIGNAL_FILES + Common.EQUAL + nFiles + Common.EOL);
      
      countFiles = 0;
      for (int i = 0; i < files1.length; i++) {
        String name1 = files1[i].getName();
        File[] files2 = files1[i].listFiles();
        if (files2 == null) {
          isSuccess = false;
          break;
        } else {
          for (int j = 0; j < files2.length; j++) {
            String name2 = files2[j].getName();
            File[] files3 = files2[j].listFiles();
            if (files3 == null) {
              isSuccess = false;
              break;
            } else {
              for (int k = 0; k < files3.length; k++) {
                if (_isCanceled) {
                  isSuccess = false;
                  break;
                }
                String name3 = files3[k].getName();
                SignalResultReader reader = new SignalResultReader(files3[k]);
                reader.read();
                boolean tmpisSuccess = reader.isSuccess();
                if (tmpisSuccess) {
                  int nSignales = reader.getNumSignals();
                  int[] intersectionIDStart = reader.getIntersectionIDSource();
                  int[] intersectionIDEnd = reader.getIntersectionIDDestination();
                  int[] signalState = reader.getSignalState();
                  
                  append(_buffer, bw, Common.EOL);
                  append(_buffer, bw, LABEL_STEP_NUMBER + Common.EQUAL + countFiles + Common.EOL);
                  append(_buffer, bw, LABEL_FILE_NAME + Common.EQUAL + name1 + "_" + name2 + "_" + name3 + Common.EOL);
                  append(_buffer, bw, LABEL_NUM_SIGNALS + Common.EQUAL + nSignales + Common.EOL);
                  
                  for (int m = 0; m < nSignales; m++) {
                    append(_buffer, bw, intersectionIDStart[m] + Common.COMMA);
                    append(_buffer, bw, intersectionIDEnd[m] + Common.COMMA);
                    append(_buffer, bw, signalState[m] + Common.EOL);
                  }
                  countFiles++;
                } else {
                  isSuccess = false;
                  break;
                }
              }
            }
            if (isSuccess == false) {
              break;
            }
          }
        }
        if (isSuccess == false) {
          break;
        }
      }
      append(_buffer, bw, Common.EOL);

      if (countFiles != nFiles) isSuccess = false;
      if (isSuccess) flushBuffer(_buffer, bw);
    }
    
    _logger.info("Finish converting signal result.");
    
    return isSuccess;
  }
  
  private static void flushBuffer(StringBuffer buffer, BufferedWriter writer) throws IOException {
    if (buffer.length() == 0) return;
    writer.write(buffer.toString());
    buffer.setLength(0);
  }

  private static void append(StringBuffer buffer, BufferedWriter writer, String str) throws IOException {
    buffer.append(str);
    if (buffer.length() >= THRESHOLD_TO_SAVE) {
      flushBuffer(buffer, writer);
    }
  }
}
