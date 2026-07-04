package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import static org.junit.Assert.*;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.AmuVector;

import org.junit.Test;

public class AmuVectorTest {
	@Test
	public void testCalcAngle() {
		AmuVector v1 = new AmuVector(1.0, 0.0, 0.0);
		AmuVector v2 = new AmuVector(Math.sqrt(3.0), 1.0, 0.0);
		double angle = v2.calcAngle(v1);
		assertEquals(30.0, Math.toDegrees(angle), 0.0000001);
	}

	@Test
	public void testSize() {
		AmuVector v = new AmuVector(1.0, 2.0, 3.0);
		double size = v.size();
		assertEquals(Math.sqrt(1.0 + 4.0 + 9.0), size, Math.ulp(1.0));
	}

	@Test
	public void testCalcScalar() {
		AmuVector v1 = new AmuVector(1.0, 2.0, 3.0);
		AmuVector v2 = new AmuVector(4.0, 5.0, 6.0);
		double scalar = v1.calcScalar(v2); 
		assertEquals(1.0*4.0 + 2.0*5.0 + 3.0*6.0, scalar, Math.ulp(1.0));
	}
}
