package jp.ac.u_tokyo.t.q.adventure.mates.model;

/** Lossless keys for the solver's category-model pairs and legacy vehicle IDs. */
public final class VehicleFamilyId {
  private VehicleFamilyId() {
  }

  // Keep the two parts separate. Model 10 in category 2 is not category 3, model 0.
  // Use one primitive per vehicle sample, including unsigned 32-bit model numbers.
  public static long parse(String field) {
    String text = field.trim();
    if (text.equals("0")) return 0;
    int dash = text.indexOf('-');
    // In the old format only the last digit identifies the model.
    int split = dash < 0 ? text.length() - 1 : dash;
    long category = number(text, 0, split, Integer.MAX_VALUE);
    long model = number(text, dash < 0 ? split : split + 1, text.length(), 0xffffffffL);
    return (category << 32) | model;
  }

  private static long number(String text, int start, int end, long max) {
    if (start >= end) throw new NumberFormatException(text);
    long value = 0;
    for (int i = start; i < end; i++) {
      int digit = text.charAt(i) - '0';
      if (digit < 0 || digit > 9) throw new NumberFormatException(text);
      value = 10 * value + digit;
      if (value > max) throw new NumberFormatException(text);
    }
    return value;
  }

  public static String format(long id) {
    return (id >>> 32) + "-" + (id & 0xffffffffL);
  }

  // Retain integer fields in converted files where the old syntax is unambiguous.
  public static String toTimeline(long id) {
    long category = id >>> 32;
    long model = id & 0xffffffffL;
    if (model > 9 || (category == 0 && model != 0)) return format(id);
    return Long.toString(category * 10 + model);
  }
}
