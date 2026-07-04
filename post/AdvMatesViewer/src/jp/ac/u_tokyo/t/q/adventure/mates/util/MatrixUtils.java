package jp.ac.u_tokyo.t.q.adventure.mates.util;

import jp.ac.u_tokyo.t.q.adventure.mates.ui.render.Point3f;

/**
 * 行列に関する計算などを行う。
 * 関数の引数にあるfloat[]は、長さ16の配列で4x4行列に相当するものである。
 * 行列のi行j列成分は、配列の第(j*4+i)番目の要素となる。
 * たとえば、0行2列成分は、配列の第8番目の要素となる。
 * (行列の「i行」「j列」および、配列の「第k番目」は、いずれも0から数え始める。)
 */
public class MatrixUtils {
  public static final int LENGTH_OF_MATRIX_AS_ARRAY = 16;
  
  public static void copyMatrix(float[] source, float[] target) {
    for (int i = 0; i < source.length; i++) {
      target[i] = source[i];
    }
  }
  
  public static void setIdentityMatrix(float[] target) {
    target[0] = 1;
    target[1] = 0;
    target[2] = 0;
    target[3] = 0;
    target[4] = 0;
    target[5] = 1;
    target[6] = 0;
    target[7] = 0;
    target[8] = 0;
    target[9] = 0;
    target[10] = 1;
    target[11] = 0;
    target[12] = 0;
    target[13] = 0;
    target[14] = 0;
    target[15] = 1;
  }
  
  public static void setZeroMatrix(float[] target) {
    target[0] = 0;
    target[1] = 0;
    target[2] = 0;
    target[3] = 0;
    target[4] = 0;
    target[5] = 0;
    target[6] = 0;
    target[7] = 0;
    target[8] = 0;
    target[9] = 0;
    target[10] = 0;
    target[11] = 0;
    target[12] = 0;
    target[13] = 0;
    target[14] = 0;
    target[15] = 0;
  }
  
  public static void transform(Point3f target, float[] matrix) {
    float tmpX = target.x * matrix[0] + target.y * matrix[4] + target.z * matrix[8] + matrix[12];
    float tmpY = target.x * matrix[1] + target.y * matrix[5] + target.z * matrix[9] + matrix[13];
    float tmpZ = target.x * matrix[2] + target.y * matrix[6] + target.z * matrix[10] + matrix[14];
    target.x = tmpX;
    target.y = tmpY;
    target.z = tmpZ;
  }
  
  /**
   * 2つの行列の積を計算する。
   * 2つの行列をmRとmLとして、mL * mRを計算する。
   * @param mR 右の行列
   * @param mL 左の行列
   * @param target 積の計算結果の行列
   */
  public static void multiply(float[] mR, float[] mL, float[] target) {
    //@formatter:off
    //第0列
    target[ 0] = mL[ 0] * mR[ 0] + mL[ 4] * mR[ 1] + mL[ 8] * mR[ 2] + mL[12] * mR[ 3];
    target[ 1] = mL[ 1] * mR[ 0] + mL[ 5] * mR[ 1] + mL[ 9] * mR[ 2] + mL[13] * mR[ 3];
    target[ 2] = mL[ 2] * mR[ 0] + mL[ 6] * mR[ 1] + mL[10] * mR[ 2] + mL[14] * mR[ 3];
    target[ 3] = mL[ 3] * mR[ 0] + mL[ 7] * mR[ 1] + mL[11] * mR[ 2] + mL[15] * mR[ 3];
    //第1列
    target[ 4] = mL[ 0] * mR[ 4] + mL[ 4] * mR[ 5] + mL[ 8] * mR[ 6] + mL[12] * mR[ 7];
    target[ 5] = mL[ 1] * mR[ 4] + mL[ 5] * mR[ 5] + mL[ 9] * mR[ 6] + mL[13] * mR[ 7];
    target[ 6] = mL[ 2] * mR[ 4] + mL[ 6] * mR[ 5] + mL[10] * mR[ 6] + mL[14] * mR[ 7];
    target[ 7] = mL[ 3] * mR[ 4] + mL[ 7] * mR[ 5] + mL[11] * mR[ 6] + mL[15] * mR[ 7];
    //第2列
    target[ 8] = mL[ 0] * mR[ 8] + mL[ 4] * mR[ 9] + mL[ 8] * mR[10] + mL[12] * mR[11];
    target[ 9] = mL[ 1] * mR[ 8] + mL[ 5] * mR[ 9] + mL[ 9] * mR[10] + mL[13] * mR[11];
    target[10] = mL[ 2] * mR[ 8] + mL[ 6] * mR[ 9] + mL[10] * mR[10] + mL[14] * mR[11];
    target[11] = mL[ 3] * mR[ 8] + mL[ 7] * mR[ 9] + mL[11] * mR[10] + mL[15] * mR[11];
    //第3列
    target[12] = mL[ 0] * mR[12] + mL[ 4] * mR[13] + mL[ 8] * mR[14] + mL[12] * mR[15];
    target[13] = mL[ 1] * mR[12] + mL[ 5] * mR[13] + mL[ 9] * mR[14] + mL[13] * mR[15];
    target[14] = mL[ 2] * mR[12] + mL[ 6] * mR[13] + mL[10] * mR[14] + mL[14] * mR[15];
    target[15] = mL[ 3] * mR[12] + mL[ 7] * mR[13] + mL[11] * mR[14] + mL[15] * mR[15];
    //@formatter:on
  }
  
  /**
   * 変換行列に平行移動を施す
   * @param target 行列を表す配列
   * @param point 平行移動量
   */
  public static void translatePlus(float[] target, Point3f point) {
    target[12] += point.x;
    target[13] += point.y;
    target[14] += point.z;
  }
  
  /**
   * 変換行列に平行移動を施す
   * @param target 行列を表す配列
   * @param point 平行移動量
   */
  public static void translateMinus(float[] target, Point3f point) {
    target[12] -= point.x;
    target[13] -= point.y;
    target[14] -= point.z;
  }
  
  public static String toStringFromMarix(float[] target) {
    StringBuffer sb = new StringBuffer();
    for (int i = 0; i < LENGTH_OF_MATRIX_AS_ARRAY; i++) {
      if (sb.length() > 0) {
        sb.append(Common.COMMA);
      }
      sb.append(target[i]);
    }
    return sb.toString();
  }
}
