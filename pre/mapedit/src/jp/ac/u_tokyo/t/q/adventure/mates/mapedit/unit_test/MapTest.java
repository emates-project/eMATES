package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import static org.junit.Assert.*;

import java.util.Iterator;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.RefObject;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;

import org.junit.Test;


public class MapTest {
	@Test
	public void testCreateIntsec() {
		Map map = new Map();
		
		Intsec intsec;
		intsec = map.createIntsec(0);
		assertNotNull(intsec);
	}
	
	@Test
	public void testCreateRoad() {
		Map map = new Map();
		
		Intsec intsec;
		intsec = map.createIntsec(0);
		intsec.setMapPos(100, 50, 0);
		intsec = map.createIntsec(1);
		intsec.setMapPos(120, 70, 0);
		
		RefObject<Boolean> isAlready = new RefObject<Boolean>(false);
		Road road = map.createRoad(map.getIntsec(0), map.getIntsec(1), isAlready);
		assertNotNull(road);
	}

	@Test
	public void testNextRoad() {
		Map map = new Map();
		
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
		
		int count = 0;
		RefObject<Iterator<Integer>> it = new RefObject<Iterator<Integer>>(null);
		Road road = map.nextRoad(it, true);
	    while (road != null){
	    	count++;
	    	road = map.nextRoad(it);
	    }
	    assertEquals(count, 2);
	}
	
	@Test
	public void testNextIntsec() {
		Map map = new Map();
		
		Intsec intsec;
		intsec = map.createIntsec(0);
		intsec.setMapPos(100, 50, 0);
		intsec = map.createIntsec(1);
		intsec.setMapPos(120, 70, 0);
		intsec = map.createIntsec(2);
		intsec.setMapPos(90, 40, 0);		
		
		int count = 0;
		RefObject<Iterator<Integer>> it = new RefObject<Iterator<Integer>>(null);
		intsec = map.nextIntsec(it, true);
	    while (intsec != null){
	    	count++;
	    	intsec = map.nextIntsec(it);
	    }
	    assertEquals(count, 3);
	}	
}
