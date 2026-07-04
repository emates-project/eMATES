package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import static org.junit.Assert.*;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.CombiningLinks;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MainWindow;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapEdit;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapFrame;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.RefObject;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.filter.OSMWayConFilter;

import org.junit.Test;

public class OSMWayConFilterTest {
	private static Intsec MakeIntsec(int id, double x, double y, double z){
		Intsec intsec = new Intsec(id);
		intsec.setMapPos(x, y, z);
		return intsec;
	}
	private static Road MakeRoad(int id, Intsec intsec1, Intsec intsec2){
		Road road = new Road(id, intsec1, intsec2);
		intsec1.addRoad(intsec2.getIntsecId(), road);
		intsec2.addRoad(intsec1.getIntsecId(), road);
		return road;
	}

	@Test
	public void testDetectCombineTarget1() {
		// Make intsecs
		Intsec intsec1 = MakeIntsec(1, 0, 0, 0);
		Intsec intsec2 = MakeIntsec(2, 100, 0, 0);
		Intsec intsec3 = MakeIntsec(3, 100, 100, 0);
		Intsec intsec4 = MakeIntsec(4, 200, 100, 0);
		Intsec intsec5 = MakeIntsec(5, 200, 200, 0);

		// Connect intsecs with road
		Road road1 = MakeRoad(1, intsec1, intsec2);
		Road road2 = MakeRoad(2, intsec2, intsec3);
		Road road3 = MakeRoad(3, intsec3, intsec4);
		Road road4 = MakeRoad(4, intsec4, intsec5);

		// Set number of lanes
		road1.setLane2();
		road2.setLane2();
		road3.setLane2();
		road4.setLane4();
		
		// Do filtering
		OSMWayConFilter filter = new OSMWayConFilter();
		CombiningLinks result = filter.detectCombineTarget(road2);

		// Check result
		assertTrue(result.nLanes == 2);
		assertTrue(result.startNode.getIntsecId() == 1 || result.startNode.getIntsecId() == 4);
		assertTrue(result.endNode.getIntsecId() == 4 || result.endNode.getIntsecId() == 1);
		
		assertTrue(result.midLinks.length == 3);
		ArrayList<Integer> validRoadIds = new ArrayList<Integer>( Arrays.asList(1, 2, 3) );
		for(Road road : result.midLinks){
			assertTrue(validRoadIds.contains(road.getRoadId()));
		}

		assertTrue(result.midNodes.length == 2);
		ArrayList<Integer> validIntsecIds = new ArrayList<Integer>( Arrays.asList(2, 3) );
		for(Intsec intsec : result.midNodes){
			assertTrue(validIntsecIds.contains(intsec.getIntsecId()));
		}
	}

	@Test
	public void testDetectCombineTarget2() {
		// Make intsecs
		Intsec intsec1 = MakeIntsec(1, 0, 0, 0);
		Intsec intsec2 = MakeIntsec(2, 100, 0, 0);
		Intsec intsec3 = MakeIntsec(3, 100, 100, 0);
		Intsec intsec4 = MakeIntsec(4, 200, 100, 0);
		Intsec intsec5 = MakeIntsec(5, 200, 200, 0);
		Intsec intsec6 = MakeIntsec(6, 100, -100, 0);
		
		// Connect intsecs with road
		Road road1 = MakeRoad(1, intsec1, intsec2);
		Road road2 = MakeRoad(2, intsec2, intsec3);
		Road road3 = MakeRoad(3, intsec3, intsec4);
		Road road4 = MakeRoad(4, intsec4, intsec5);
		
		// Set number of lanes
		road1.setLane4();
		road2.setLane4();
		road3.setLane4();
		road4.setLane2();

		// Add branch to intsec2
		Road road5 = MakeRoad(5, intsec2, intsec6);
		road5.setLane4();

		// Do filtering
		OSMWayConFilter filter = new OSMWayConFilter();
		CombiningLinks result = filter.detectCombineTarget(road2);

		// Check result
		assertTrue(result.nLanes == 4);
		assertTrue(result.startNode.getIntsecId() == 2 || result.startNode.getIntsecId() == 4);
		assertTrue(result.endNode.getIntsecId() == 4 || result.endNode.getIntsecId() == 2);
		assertTrue(result.midLinks.length == 2);
		ArrayList<Integer> validRoadIds = new ArrayList<Integer>( Arrays.asList(2, 3) );
		for(Road road : result.midLinks){
			assertTrue(validRoadIds.contains(road.getRoadId()));
		}

		assertTrue(result.midNodes.length == 1);
		assertTrue(result.midNodes[0].getIntsecId() == 3);
	}

	@Test
	public void testDetectCombineTarget3() {
		// Make intsecs
		Intsec intsec1 = MakeIntsec(1, 0, 0, 0);
		Intsec intsec2 = MakeIntsec(2, 100, 0, 0);
		Intsec intsec3 = MakeIntsec(3, 100, 100, 0);
		Intsec intsec4 = MakeIntsec(4, 200, 100, 0);
		Intsec intsec5 = MakeIntsec(5, 100, 200, 0);
		Intsec intsec6 = MakeIntsec(6, 100, -100, 0);
		
		// Connect intsecs with road
		Road road1 = MakeRoad(1, intsec1, intsec2);
		Road road2 = MakeRoad(2, intsec2, intsec3);
		Road road3 = MakeRoad(3, intsec3, intsec4);
		
		// Set number of lanes
		road1.setLane2();
		road2.setLane2();
		road3.setLane2();
		
		// Add branch to intsec3
		Road road4 = MakeRoad(4, intsec3, intsec5);
		road4.setLane2();

		// Add branch to intsec2
		Road road5 = MakeRoad(5, intsec2, intsec6);
		road5.setLane2();

		// Do filtering. Both ends of road2 are branched, so CombiningLinks sould not be found.
		OSMWayConFilter filter = new OSMWayConFilter();
		CombiningLinks result = filter.detectCombineTarget(road2);

		// Check result
		assertNull(result);
	}
	
	@Test
	public void testDetectCombineTarget4() {
		MainWindow mainWindow = new MainWindow(null);
		MapFrame mapFrame = new MapFrame();
		Map map = new Map();
		MapEdit.app.init(mainWindow, mapFrame, map);
		mainWindow.init();
		map.init();

		// Make intsecs
		Intsec intsec;
		intsec = MapEdit.app.getMap().createIntsec(0);
		intsec.setMapPos(0, 0, 0);

		intsec = MapEdit.app.getMap().createIntsec(1);
		intsec.setMapPos(100, 0, 0);
		
		intsec = MapEdit.app.getMap().createIntsec(2);
		intsec.setMapPos(100, 100, 0);

		intsec = MapEdit.app.getMap().createIntsec(3);
		intsec.setMapPos(200, 100, 0);

		intsec = MapEdit.app.getMap().createIntsec(4);
		intsec.setMapPos(200, 100, 0);

		// Connect intsecs with road
		RefObject<Boolean> bAlready = new RefObject<Boolean>(false);
		Road road;
		road = MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(0),
				MapEdit.app.getMap().getIntsec(1),
				bAlready);
		road.setLane2();

		road = MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(1),
				MapEdit.app.getMap().getIntsec(2),
				bAlready);
		road.setLane2();

		road = MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(2),
				MapEdit.app.getMap().getIntsec(3),
				bAlready);
		road.setLane2();

		road = MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(3),
				MapEdit.app.getMap().getIntsec(4),
				bAlready);
		road.setLane4();
		
		// Do filtering
		Road targetRoad = MapEdit.app.getMap().getRoad(1, 2);
		OSMWayConFilter filter = new OSMWayConFilter();
		CombiningLinks result = filter.detectCombineTarget(targetRoad);

		// Check result
		assertTrue(result.nLanes == 2);
		assertTrue(result.startNode.getIntsecId() == 0 || result.startNode.getIntsecId() == 3);
		assertTrue(result.endNode.getIntsecId() == 3 || result.endNode.getIntsecId() == 0);
		
		assertTrue(result.midLinks.length == 3);
		ArrayList<Integer> validRoadIds = new ArrayList<Integer>( Arrays.asList(0, 1, 2) );
		for(Road iRoad : result.midLinks){
			assertTrue(validRoadIds.contains(iRoad.getRoadId()));
		}

		assertTrue(result.midNodes.length == 2);
		ArrayList<Integer> validIntsecIds = new ArrayList<Integer>( Arrays.asList(1, 2) );
		for(Intsec iIntsec : result.midNodes){
			assertTrue(validIntsecIds.contains(iIntsec.getIntsecId()));
		}
	}

	@Test
	public void testDetectAllCombineTargets1() {
		MainWindow mainWindow = new MainWindow(null);
		MapFrame mapFrame = new MapFrame();
		Map map = new Map();
		MapEdit.app.init(mainWindow, mapFrame, map);
		mainWindow.init();
		map.init();

		// Make intsecs
		Intsec intsec;
		intsec = MapEdit.app.getMap().createIntsec(0);
		intsec.setMapPos(0, 0, 0);

		intsec = MapEdit.app.getMap().createIntsec(1);
		intsec.setMapPos(100, 0, 0);

		intsec = MapEdit.app.getMap().createIntsec(2);
		intsec.setMapPos(100, 100, 0);

		intsec = MapEdit.app.getMap().createIntsec(3);
		intsec.setMapPos(200, 100, 0);

		intsec = MapEdit.app.getMap().createIntsec(4);
		intsec.setMapPos(200, 200, 0);

		// Connect intsecs with road
		RefObject<Boolean> bAlready = new RefObject<Boolean>(false);
		Road road;
		road = MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(0),
				MapEdit.app.getMap().getIntsec(1),
				bAlready);
		road.setLane2();

		road = MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(1),
				MapEdit.app.getMap().getIntsec(2),
				bAlready);
		road.setLane2();

		road = MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(2),
				MapEdit.app.getMap().getIntsec(3),
				bAlready);
		road.setLane2();

		road = MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(3),
				MapEdit.app.getMap().getIntsec(4),
				bAlready);
		road.setLane4();

		// Do filtering
		OSMWayConFilter filter = new OSMWayConFilter();
		List<CombiningLinks> linksList = filter.detectAllCombineTargets();

		// Check result
		assertTrue(linksList.size() == 1);
		CombiningLinks result = linksList.get(0);
		
		assertTrue(result.nLanes == 2);
		assertTrue(result.startNode.getIntsecId() == 0 || result.startNode.getIntsecId() == 3);
		assertTrue(result.endNode.getIntsecId() == 3 || result.endNode.getIntsecId() == 0);
		
		assertTrue(result.midLinks.length == 3);
		ArrayList<Integer> validRoadIds = new ArrayList<Integer>( Arrays.asList(0, 1, 2) );
		for(Road iRoad : result.midLinks){
			assertTrue(validRoadIds.contains(iRoad.getRoadId()));
		}

		assertTrue(result.midNodes.length == 2);
		ArrayList<Integer> validIntsecIds = new ArrayList<Integer>( Arrays.asList(1, 2) );
		for(Intsec iIntsec : result.midNodes){
			assertTrue(validIntsecIds.contains(iIntsec.getIntsecId()));
		}
	}

	@Test
	public void testDetectAllCombineTargets2() {
		MainWindow mainWindow = new MainWindow(null);
		MapFrame mapFrame = new MapFrame();
		Map map = new Map();
		MapEdit.app.init(mainWindow, mapFrame, map);
		mainWindow.init();
		map.init();

		// Make intsecs
		Intsec intsec;
		intsec = MapEdit.app.getMap().createIntsec(0);
		intsec.setMapPos(100, 0, 0);

		intsec = MapEdit.app.getMap().createIntsec(1);
		intsec.setMapPos(200, 0, 0);

		intsec = MapEdit.app.getMap().createIntsec(2);
		intsec.setMapPos(300, 0, 0);

		intsec = MapEdit.app.getMap().createIntsec(3);
		intsec.setMapPos(400, 0, 0);

		intsec = MapEdit.app.getMap().createIntsec(4);
		intsec.setMapPos(500, 0, 0);

		intsec = MapEdit.app.getMap().createIntsec(5);
		intsec.setMapPos(600, 0, 0);

		intsec = MapEdit.app.getMap().createIntsec(6);
		intsec.setMapPos(700, 0, 0);

		intsec = MapEdit.app.getMap().createIntsec(7);
		intsec.setMapPos(800, 0, 0);

		intsec = MapEdit.app.getMap().createIntsec(8);
		intsec.setMapPos(300, 100, 0);

		intsec = MapEdit.app.getMap().createIntsec(9);
		intsec.setMapPos(600, 100, 0);

		// Connect intsecs with road
		RefObject<Boolean> bAlready = new RefObject<Boolean>(false);
		for(int i=0; i<7; i++){
			MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(i),
				MapEdit.app.getMap().getIntsec(i+1),
				bAlready);
		}

		// Add branch road to the roads
		MapEdit.app.getMap().createRoad(
			MapEdit.app.getMap().getIntsec(2),
			MapEdit.app.getMap().getIntsec(8),
			bAlready);
		MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(5),
				MapEdit.app.getMap().getIntsec(9),
				bAlready);

		// Do filtering
		OSMWayConFilter filter = new OSMWayConFilter();
		List<CombiningLinks> linksList = filter.detectAllCombineTargets();

		// Check result
		assertTrue(linksList.size() == 3);
		for(CombiningLinks links : linksList){
			assertTrue(links.nLanes == 2);
			int startId = links.startNode.getIntsecId();
			int endId = links.endNode.getIntsecId();
			if((startId == 0 && endId == 2) || (startId == 2 && endId == 0)){
				//System.out.println(links.midLinks.length);
				assertTrue(links.midLinks.length == 2);
				ArrayList<Integer> validRoadIds = new ArrayList<Integer>( Arrays.asList(0, 1) );
				for(Road iRoad : links.midLinks){
					assertTrue(validRoadIds.contains(iRoad.getRoadId()));
				}
				assertTrue(links.midNodes.length == 1);
				assertTrue(links.midNodes[0].getIntsecId() == 1);
			}else if((startId == 2 && endId == 5) || (startId == 5 && endId == 2)){
				assertTrue(links.midLinks.length == 3);
				ArrayList<Integer> validRoadIds = new ArrayList<Integer>( Arrays.asList(2, 3, 4) );
				for(Road iRoad : links.midLinks){
					assertTrue(validRoadIds.contains(iRoad.getRoadId()));
				}

				assertTrue(links.midNodes.length == 2);
				ArrayList<Integer> validIntsecIds = new ArrayList<Integer>( Arrays.asList(3, 4) );
				for(Intsec iIntsec : links.midNodes){
					assertTrue(validIntsecIds.contains(iIntsec.getIntsecId()));
				}					
			}else if((startId == 5 && endId == 7) || (startId == 7 && endId == 5)){
				assertTrue(links.midLinks.length == 2);
				ArrayList<Integer> validRoadIds = new ArrayList<Integer>( Arrays.asList(5, 6) );
				for(Road iRoad : links.midLinks){
					assertTrue(validRoadIds.contains(iRoad.getRoadId()));
				}

				assertTrue(links.midNodes.length == 1);
				assertTrue(links.midNodes[0].getIntsecId() == 6);
			}else{
				fail("Find illegal startNode");
			}
		}
	}
}
