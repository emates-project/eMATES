package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import static org.junit.Assert.*;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;

import org.junit.Test;

public class RoadTest {
	@Test
	public void testGetIntsecType() {
		Intsec intsec1 = new Intsec(0);
		intsec1.setMapPos(1.1, 2.2, 3.3);
		
		Intsec intsec2 = new Intsec(1);
		intsec2.setMapPos(4.4, 5.5, 6.6);

		Road road = new Road(0, intsec1, intsec2);
		
		assertEquals(Road.ROAD_IT_SMALL, road.getIntsecType(0));
		assertEquals(Road.ROAD_IT_LARGE, road.getIntsecType(1));
	}
	
	@Test
	public void testGetDistance() {
		Intsec intsec1 = new Intsec(0);
		intsec1.setMapPos(1.1, 2.2, 3.3);
		
		Intsec intsec2 = new Intsec(1);
		intsec2.setMapPos(4.4, 5.5, 6.6);

		Road road = new Road(0, intsec1, intsec2);
		double distance = road.getDistance();

		assertEquals(Math.sqrt(3.3 * 3.3 * 3), distance, 0.000001);
	}

	@Test
	public void testCopyLane() {
		Intsec intsec1 = new Intsec(0);
		intsec1.setMapPos(1.1, 2.2, 3.3);
		
		Intsec intsec2 = new Intsec(1);
		intsec2.setMapPos(4.4, 5.5, 6.6);

		Road road1 = new Road(0, intsec1, intsec2);
		road1.setLane4();
		assertTrue(road1.isLane4());
		
		Intsec intsec3 = new Intsec(1);
		intsec1.setMapPos(3.3, 2.2, 1.1);
		
		Intsec intsec4 = new Intsec(2);
		intsec2.setMapPos(6.6, 5.5, 4.4);

		Road road2 = new Road(0, intsec3, intsec4);
		road2.setLane2();
		assertTrue(road2.isLane2());
		
		road2.copyLane(road1);
		assertTrue(road2.isLane4());
	}
}
