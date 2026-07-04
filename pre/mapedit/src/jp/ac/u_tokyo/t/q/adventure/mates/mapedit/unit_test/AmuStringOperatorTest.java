package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import static org.junit.Assert.*;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.AmuStringOperator;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.RefObject;

import org.junit.Test;

public class AmuStringOperatorTest {
	@Test
	public void testGetStrippedStringForEach() {
		String source;
		RefObject<String> refLines = new RefObject<String>("");
		
		source= 
			"The quick brown fox jumps over the lazy dog\n" + 
			"\tThe quick brown fox jumps over the lazy dog\n";
		refLines.value = source;
		AmuStringOperator.getStrippedStringForEach(refLines, " \n\t");
		assertTrue(refLines.value.equals("ThequickbrownfoxjumpsoverthelazydogThequickbrownfoxjumpsoverthelazydog"));
		
		source= 
			"The quick brown fox jumps over the lazy dog\n" + 
			"The quick brown fox jumps over the lazy dog\n";
		refLines.value = source;
		AmuStringOperator.getStrippedStringForEach(refLines, "\t");
		assertTrue(refLines.value.equals("The quick brown fox jumps over the lazy dog\nThe quick brown fox jumps over the lazy dog\n"));
	}

	@Test
	public void testGetSubstantialString() {
		String source;
		RefObject<String> refLines = new RefObject<String>("");
		
		source= 
			"The quick brown fox jumps over the lazy dog\n" + 
			"# This is a commnet/これはコメント/هذا التعليق/이것은 주석이다\n" + 
			"The quick brown fox jumps over the lazy dog\n";
		refLines.value = source;
		AmuStringOperator.getSubstantialString(refLines, '#');
		assertTrue(refLines.value.equals("The quick brown fox jumps over the lazy dog\n"));

		source=  
			"The quick brown fox jumps over the lazy dog # This is a commnet/これはコメント/هذا التعليق/이것은 주석이다\n" + 
			"The quick brown fox jumps over the lazy dog\n";
		refLines.value = source;
		AmuStringOperator.getSubstantialString(refLines, '#');
		assertTrue(refLines.value.equals("The quick brown fox jumps over the lazy dog "));
		
		source= "The quick brown fox jumps over the lazy dog";
			refLines.value = source;
			AmuStringOperator.getSubstantialString(refLines, '#');
			assertTrue(refLines.value.equals("The quick brown fox jumps over the lazy dog"));
	}
}
