package jp.ac.u_tokyo.t.q.adventure.mates.util;

import java.io.File;
import java.util.ArrayList;
import java.util.logging.Level;

/**
 * プロジェクト全体で使用できる定数や関数を定義するクラスである。
 */
public class Common {
  //@formatter:off
  /**
   * このアプリの全クラスに適用するログ詳細レベルのデフォルト値
   * SEVERE (最高値)<br>
   * WARNING<br>
   * INFO<br>
   * CONFIG<br>
   * FINE<br>
   * FINER<br>
   * FINEST (最低値)<br>
   * OFF
   */
  public static final Level   GLOBAL_LOG_LEVEL              = Level.INFO;
  public static final float   ALPHA_FOR_OPAQUE              = 1.0f;
  /**
   * リソースから製品名を参照するための文字列
   */
  public static final String  RESOURCE_KEY_PRODUCT_NAME     = "Product.name";
  /**
   * リソースから製品のバージョンを参照するための文字列
   */
  public static final String  RESOURCE_KEY_PRODUCT_VERSION  = "Product.version";
  /**
   * リソースからビルド番号を参照するための文字列
   */
  public static final String  RESOURCE_KEY_BUILD_NUMBER     = "Product.buildNumber";
  /**
   * 誤差判定の閾値
   */
  public static final double  EPS                          = 1.0e-6;
  /**
   * ファイルパスの区切り文字
   */
  public static final String  FILE_SEARATOR                = System.getProperty("file.separator");
  /**
   * 改行記号
   */
  public static final String  EOL                          = System.getProperty("line.separator");
  
  public static final String  BLANK                        = "";
  
  public static final String  SPACE                        = " ";
  
  public static final String  COMMA                        = ",";
  
  public static final String  DOT                          = ".";
  
  public static final String  EQUAL                        = "=";
  
  public static final String  DOUBLE_QUOTATION             = "\"";
  
  public static final String  IMAGE_TYPE_PNG               = "PNG";
  
  public static final String  IMAGE_TYPE_JPG               = "JPG";
  
  public static final String  LABEL_TRUE                   = "true";
  
  public static final String  LABEL_FALSE                  = "false";
  
  public static final String  LABEL_ON                     = "on";
  
  public static final String  LABEL_OFF                    = "off";
  /**
   * 1つ以上の連続する空白文字を表す正規表現
   * ここでいう空白文字は、半角スペース、タブ等を含むもので、
   * Javaの正規表現では\sで表される。
   */
  public static final String  REGULAR_EXPRESSION_SEQUENCE_OF_SPACE           = "[\\s]+";
  /**
   * 作業用ディレクトリ
   */
  public static final File    TMPDIR                       = new File(System.getProperty("java.io.tmpdir"));
  /**
   * 作業用ディレクトリのパス
   */
  public static final String  PATH_TMPDIR                  = TMPDIR.getAbsolutePath() + FILE_SEARATOR + "AdvMatesViewer" + FILE_SEARATOR;
  /**
   * モデルファイルの読み込みを高速化するためのキャッシュファイルを作るディレクトリのパス
   */
  public static final String  PATH_CHACHE_DIR              = PATH_TMPDIR + "cache" + FILE_SEARATOR;
  /**
   * ムービー作成に用いる画像の保存先
   */
  public static final String  PATH_DIR_FOR_IMAGE           = PATH_TMPDIR + "image" + FILE_SEARATOR;
  
  public static final int     LENGTH_OF_BYTE               = 1;
  
  public static final int     LENGTH_OF_INT                = 4;
  
  public static final int     LENGTH_OF_FLOAT              = 4;
  
  public static final int     LENGTH_OF_DOUBLE             = 8;
  
  public static final float   COLOR_ALPHA_CHANNEL_OF_OPAQUE_IN_FLOAT = 1.0f;
  
  public static final String  USER_DIR                     = System.getProperty("user.dir");
  //@formatter:on
  
  /**
   * 番号に1を加算して戻す。
   * 内部処理では、粒子番号等は配列のインデックスになっていることもあり0始まりだが、
   * 画面表示等の出力においては1始まりの番号が求められる。
   * @param id 車両番号
   * @return 画面表示用などに使用する車両番号
   */
  public static int getIDForDisplay(int id) {
    return id + 1;
  }
  
  public static float toRadianFromDegree(float degree) {
    float radian = (float) (Math.PI * degree / 180);
    return radian;
  }
  
  public static byte[] copyArrayByte(byte[] arrayIn) {
    byte[] arrayOut = null;
    if (arrayIn != null) {
      arrayOut = new byte[arrayIn.length];
      for (int i = 0; i < arrayIn.length; i++) {
        arrayOut[i] = arrayIn[i];
      }
    }
    return arrayOut;
  }
  
  public static byte[] copyArrayByte(byte[] arrayIn, int newLength) {
    byte[] arrayOut = null;
    if (arrayIn != null && newLength >= 0) {
      int lengthToCopy = arrayIn.length;
      if (lengthToCopy > newLength) lengthToCopy = newLength;
      arrayOut = new byte[newLength];
      for (int i = 0; i < lengthToCopy; i++) {
        arrayOut[i] = arrayIn[i];
      }
    }
    return arrayOut;
  }
  
  public static int[] copyArrayInt(int[] arrayIn) {
    int[] arrayOut = null;
    if (arrayIn != null) {
      arrayOut = new int[arrayIn.length];
      for (int i = 0; i < arrayIn.length; i++) {
        arrayOut[i] = arrayIn[i];
      }
    }
    return arrayOut;
  }
  
  public static int[] copyArrayInt(int[] arrayIn, int newLength) {
    int[] arrayOut = null;
    if (arrayIn != null && newLength >= 0) {
      int lengthToCopy = arrayIn.length;
      if (lengthToCopy > newLength) lengthToCopy = newLength;
      arrayOut = new int[newLength];
      for (int i = 0; i < lengthToCopy; i++) {
        arrayOut[i] = arrayIn[i];
      }
    }
    return arrayOut;
  }
  
  public static float[] copyArrayFloat(float[] arrayIn) {
    float[] arrayOut = null;
    if (arrayIn != null) {
      arrayOut = new float[arrayIn.length];
      for (int i = 0; i < arrayIn.length; i++) {
        arrayOut[i] = arrayIn[i];
      }
    }
    return arrayOut;
  }
  
  public static float[] copyArrayFloat(float[] arrayIn, int newLength) {
    float[] arrayOut = null;
    if (arrayIn != null && newLength >= 0) {
      int lengthToCopy = arrayIn.length;
      if (lengthToCopy > newLength) lengthToCopy = newLength;
      arrayOut = new float[newLength];
      for (int i = 0; i < lengthToCopy; i++) {
        arrayOut[i] = arrayIn[i];
      }
    }
    return arrayOut;
  }
  
  public static int[] toIntArrayFromStringArray(String[] strings) {
    int[] array = null;
    if (strings != null && strings.length > 0) {
      boolean isOK = true;
      array = new int[strings.length];
      for (int i = 0; i < strings.length; i++) {
        try {
          array[i] = Integer.parseInt(strings[i].trim());
        } catch (Exception e) {
          isOK = false;
        }
        if (isOK == false) {
          break;
        }
      }
      if (isOK == false) {
        array = null;
      }
    }
    return array;
  }
  
  public static float[] toFloatArrayFromStringArray(String[] strings) {
    float[] array = null;
    if (strings != null && strings.length > 0) {
      boolean isOK = true;
      array = new float[strings.length];
      for (int i = 0; i < strings.length; i++) {
        try {
          array[i] = Float.parseFloat(strings[i].trim());
        } catch (Exception e) {
          isOK = false;
        }
        if (isOK == false) {
          break;
        }
      }
      if (isOK == false) {
        array = null;
      }
    }
    return array;
  }
  
  public static String[] toStringArray(ArrayList<String> list) {
    String[] array = null;
    if (list != null) {
      array = new String[list.size()];
      for (int i = 0; i < list.size(); i++) {
        array[i] = list.get(i);
      }
    }
    return array;
  }
  
  public static String[] joinStringArray(String[] array1, String[] array2) {
    if (array1 != null && array2 != null) {
      String[] array = new String[array1.length + array2.length];
      for (int i = 0; i < array1.length; i++) {
        array[i] = array1[i];
      }
      for (int i = 0; i < array2.length; i++) {
        array[i + array1.length] = array2[i];
      }
      return array;
    } else {
      if (array1 != null) {
        return array1;
      }
      if (array2 != null) {
        return array2;
      }
    }
    return null;
  }
  
  public static void computeNormalVector(float[] coords, int[] connectivity, float[] normals) {
    for (int i = 0, ix3 = 0; ix3 < connectivity.length; i++, ix3 += 3) {
      int p0x3 = connectivity[ix3 + 0] * 3;
      int p1x3 = connectivity[ix3 + 1] * 3;
      int p2x3 = connectivity[ix3 + 2] * 3;
      float p0x = coords[p0x3 + 0];
      float p0y = coords[p0x3 + 1];
      float p0z = coords[p0x3 + 2];
      float p1x = coords[p1x3 + 0];
      float p1y = coords[p1x3 + 1];
      float p1z = coords[p1x3 + 2];
      float p2x = coords[p2x3 + 0];
      float p2y = coords[p2x3 + 1];
      float p2z = coords[p2x3 + 2];
      double v1x = p1x - p0x;
      double v1y = p1y - p0y;
      double v1z = p1z - p0z;
      double v2x = p2x - p0x;
      double v2y = p2y - p0y;
      double v2z = p2z - p0z;
      double tmpNormalX = v1y * v2z - v1z * v2y;
      double tmpNormalY = v1z * v2x - v1x * v2z;
      double tmpNormalZ = v1x * v2y - v1y * v2x;
      double tmpLength = Math.sqrt(tmpNormalX * tmpNormalX + tmpNormalY * tmpNormalY + tmpNormalZ * tmpNormalZ);
      if (tmpLength > 0) {
        tmpNormalX /= tmpLength;
        tmpNormalY /= tmpLength;
        tmpNormalZ /= tmpLength;
      } else {
        tmpNormalX = 0;
        tmpNormalY = 0;
        tmpNormalZ = 0;
      }
      normals[ix3 + 0] = (float) (tmpNormalX);
      normals[ix3 + 1] = (float) (tmpNormalY);
      normals[ix3 + 2] = (float) (tmpNormalZ);
    }
  }
}
