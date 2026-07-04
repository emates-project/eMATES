package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import static org.junit.Assert.*;

import org.junit.Test;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.IntsecShape;

public class IntsecShapeTest {
	@Test
	public void testIntsecShape() {
		IntsecShape intsecShape = new IntsecShape();
		intsecShape.add(1, 1.0, 0.0, 0.0, 2);
		intsecShape.add(2, 0.0, 1.0, 0.0, 2);
		intsecShape.add(3, -1.0, 0.0, 0.0, 2);
		intsecShape.add(4, 0.0, -1.0, 0.0, 2);
		intsecShape.init();

		int numVertices = intsecShape.getNumVertices();
		assertEquals(8, numVertices);

		double[][] validCoords = {
			{ 10.5, -9.5, 0.0},
			{ 10.5,  9.5, 0.0},
			{  9.5, 10.5, 0.0},
			{ -9.5, 10.5, 0.0},
			{-10.5,  9.5, 0.0},
			{-10.5, -9.5, 0.0},
			{ -9.5,-10.5, 0.0},
			{  9.5,-10.5, 0.0}
		};

		for(int i=0; i<numVertices; i++) {
			double[] validCoord = validCoords[i];
			double[] coord = intsecShape.getCorner(i);
			assertEquals(validCoord[0], coord[0], Double.MIN_VALUE);
			assertEquals(validCoord[1], coord[1], Double.MIN_VALUE);
			assertEquals(validCoord[2], coord[2], Double.MIN_VALUE);
		}
	}
}
