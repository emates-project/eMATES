package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

public class AmuStringOperator {
	/**
	 * @brief Removes specified character string from another character string
	 * @note if character in "marks" match any substring in "result_str", they will be removed.
	 * @param[in,out] result_str result_str string to be converted
	 * @param[in] marks
	 *            character to be removed
	 */
	public static void getStrippedStringForEach(RefObject<String> result_str, final String marks) {
		String line = result_str.value;
		for(int i=0; i<marks.length(); i++){
			line = line.replace(String.valueOf(marks.charAt(i)), "");
		}
		result_str.value = line;
	}

	/**
	 * @brief Skips a comment string that starts from specified character.
	 * @note It is assumed that there is no line break character.
	 * @param[in,out] result_str result_str string to be converted
	 * @param comment_mark a character that indicate comment string
	 */
	public static void getSubstantialString(RefObject<String> result_str, final char comment_mark) {
		String line = result_str.value;
		int t = line.indexOf(String.valueOf(comment_mark));
		if (-1 < t) {
			result_str.value = line.substring(0, t);
		}
	}
	
	/**
	 * @brief Removes a no-meaning character string from another string 
	 * @note A comment string that starts from \# and empty line will be removed.
	 * @attention If you want the change a rule of removing, change the contents in this method.
	 * @param[in,out] result_str string to be converted
	 */
	public static void getAdjustString(RefObject<String> result_str) {
		// Skip comment
		getSubstantialString(result_str, '#');
		// Skip system char
		getStrippedStringForEach(result_str, " \t\n\r\f");
	}
}
