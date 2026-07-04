package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import static org.junit.Assert.*;

import java.util.Iterator;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapEdit;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.RefObject;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;

import org.junit.Test;


public class IntsecTest {
	@Test
	public void testIntsec() {
		try{
			Intsec intsec = new Intsec(0);
			intsec.setMapPos(1.1, 2.2, 3.3);
		}catch(Exception e){
			fail();
		}
	}

	@Test
	public void testSetMapPos() {
		Intsec intsec = new Intsec(0);
		intsec.setMapPos(1.1, 2.2, 3.3);		
		
		assertEquals(1.1, intsec.getMapPosX(), 0.000001);
		assertEquals(2.2, intsec.getMapPosY(), 0.000001);
		assertEquals(3.3, intsec.getMapPosZ(), 0.000001);
	}
	
	@Test
	public void testCopyMapPos() {
		Intsec intsec = new Intsec(0);
		intsec.setMapPos(1.1, 2.2, 3.3);
		
		Intsec intsecNext = new Intsec(1);
		intsecNext.copyMapPos(intsec);
		
		assertEquals(1.1, intsecNext.getMapPosX(), 0.000001);
		assertEquals(2.2, intsecNext.getMapPosY(), 0.000001);
		assertEquals(3.3, intsecNext.getMapPosZ(), 0.000001);
	}
	
	@Test
	public void testNextRoad() {
		Intsec intsec1 = new Intsec(0);
		intsec1.setMapPos(0, 0, 0);
		
		Intsec intsec2 = new Intsec(2);
		intsec2.setMapPos(10, 0, 0);
		
		Intsec intsec3 = new Intsec(3);
		intsec3.setMapPos(10, 10, 0);
				
		Road road1 = new Road(0, intsec1, intsec2);
		intsec1.addRoad(intsec2.getIntsecId(), road1);
		intsec2.addRoad(intsec1.getIntsecId(), road1);
		
		Road road2 = new Road(1, intsec2, intsec3);
		intsec2.addRoad(intsec3.getIntsecId(), road2);
		intsec3.addRoad(intsec2.getIntsecId(), road2);
		
		int count = 0;
		RefObject<Iterator<Integer>> it = new RefObject<Iterator<Integer>>(null);
		Road road = intsec2.nextRoad(it, true);
		while (road != null)
        {
			count++;
            road = intsec2.nextRoad(it);
        }
		assertEquals(2, count);
	}
	
	@Test
	public void testNextRoadByAngle(){
		Map map = new Map();
		MapEdit.app.init(null, null, map);
		
		Intsec intsec;
		intsec = map.createIntsec(0);
		intsec.setMapPos(100, 50, 0);
		intsec = map.createIntsec(1);
		intsec.setMapPos(120, 70, 0);
		intsec = map.createIntsec(2);
		intsec.setMapPos(90, 40, 0);		
		
		RefObject<Boolean> isAlready = new RefObject<Boolean>(false);
		map.createRoad(map.getIntsec(0), map.getIntsec(1), isAlready);
		map.createRoad(map.getIntsec(1), map.getIntsec(2), isAlready);

		intsec = map.getIntsec(1);
		
		int count = 0;
		RefObject<Iterator<Double>> it = new RefObject<Iterator<Double>>(null);
		Road road = intsec.nextRoadByAngle(it, true);
		while (road != null) {
			count++;
			road = intsec.nextRoadByAngle(it);
		}
		assertEquals(2, count);
	}
}
