package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import static org.junit.Assert.*;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.App;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.RefObject;

import org.junit.Test;

public class AppTest {
	@Test
	public void testMeasureLinePoint() {
		boolean isIncluded;
		RefObject<Double> result = new RefObject<Double>(0.0); 
		App app = new App();
		
		// In case:minimum(=7) < distance
		isIncluded = app.measureLinePoint(
				0, 0,
				10, 10,
				0, 10, 
				7,
				result);
		assertFalse(isIncluded);
		assertEquals(0.0, result.value, Math.ulp(1.0));
		
		// In case:distance < minimum(=7) 
		isIncluded = app.measureLinePoint(
				0, 0,
				10, 10,
				0, 10, 
				8,
				result);
		assertTrue(isIncluded);
		assertEquals(10.0 * Math.sqrt(2.0) / 2.0, result.value, 0.0000001);
	}
}
