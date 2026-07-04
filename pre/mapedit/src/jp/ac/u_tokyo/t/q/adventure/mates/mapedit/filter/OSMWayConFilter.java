package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.filter;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collection;
import java.util.HashSet;
import java.util.Iterator;
import java.util.List;
import java.util.Set;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.CombiningLinks;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapEdit;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.RefObject;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;

public class OSMWayConFilter {
  /**
   * Search and return combinable roads that are connecting with the specified road.
   * @param road the road at search start position
   * @return A CombiningLinks object. If there are no combinable roads, null will be returned.
   */
  public CombiningLinks detectCombineTarget(Road road) {
    // if road is error, then return empty CombiningLinks.
    if (road.checkError()) {
      return null;
    }
    
    // get number of lanes for the road.
    int nLanes = road.getLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_OUT) + road.getLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_IN);
    
    // if number of lanes is changed in a road, it must not target road.
    if (nLanes != (road.getLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_OUT)
        + road.getLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_IN))) {
      return null;
    }
    
    Intsec startIntsec = null;
    Intsec endIntsec = null;
    Set<Road> roads = new HashSet<Road>();
    Set<Intsec> intsecs = new HashSet<Intsec>();
    
    // trace the roads towards a smaller/larger intsec direction.
    int[] directions = { Road.ROAD_IT_SMALL, Road.ROAD_IT_LARGE };
    for (int direction : directions) {
      Intsec stopIntsec = null;
      Road currentRoad = road;
      int nextDirection = direction;
      
      while (true) {
        roads.add(currentRoad);
        
        Intsec intsec = currentRoad.getIntsec(nextDirection);
        
        int nRoads = intsec.getRoadNum();
        if (nRoads != 2) {
          stopIntsec = intsec;
          break;
        }
        
        // Get a next road.
        RefObject<Iterator<Integer>> it = new RefObject<Iterator<Integer>>(null);
        Road nextRoad = intsec.nextRoad(it, true);
        if (currentRoad.getRoadId() == nextRoad.getRoadId()) {
          nextRoad = intsec.nextRoad(it);
        }
        
        // if number of lanes is changed in a road, it is not target road.
        int nLaneAtSmallIntsec = nextRoad.getLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_OUT)
            + nextRoad.getLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_IN);
        int nLaneAtLargeIntsec = nextRoad.getLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_OUT)
            + nextRoad.getLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_IN);
        if (nLaneAtSmallIntsec != nLaneAtLargeIntsec) {
          stopIntsec = intsec;
          break;
        }
        
        // if number of lanes is different, it is not target road.
        if (nLanes != nLaneAtSmallIntsec) {
          stopIntsec = intsec;
          break;
        }
        
        intsecs.add(intsec);
        currentRoad = nextRoad;
        // start 2022/03/23 Arakawa ===============================================================
        int intsecTypeOnNextRoad = currentRoad.getIntsecType(intsec.getIntsecId());
        if (intsecTypeOnNextRoad == Road.ROAD_IT_SMALL) {
          nextDirection = Road.ROAD_IT_LARGE;
        } else if (intsecTypeOnNextRoad == Road.ROAD_IT_LARGE) {
          nextDirection = Road.ROAD_IT_SMALL;
        }
        // start 2022/03/23 Arakawa ===============================================================
      }
      if (direction == Road.ROAD_IT_SMALL) {
        startIntsec = stopIntsec;
      } else { // direction == Road.ROAD_IT_LARGE
        endIntsec = stopIntsec;
      }
    }
    
    if (roads.size() < 2) {
      return null;
    }
    
    CombiningLinks links = new CombiningLinks();
    links.nLanes = nLanes;
    links.startNode = startIntsec;
    links.endNode = endIntsec;
    links.midNodes = new Intsec[intsecs.size()];
    intsecs.toArray(links.midNodes);
    links.midLinks = new Road[roads.size()];
    roads.toArray(links.midLinks);
    
    return links;
  }
  
  /**
   * Search and return combinable roads in a map.
   * The map is the one retrieved by MapEdit.app.getMap().
   * If MapEdit.app is not initialized, an exception may occurs.
   * @return A list of CombiningLinks object. If there are no combinable roads, empty list will be returned.
   */
  public List<CombiningLinks> detectAllCombineTargets() {
    List<CombiningLinks> linksList = new ArrayList<CombiningLinks>();
    
    Collection<Road> roads = MapEdit.app.getMap().getAllRoads();
    for (Road road : roads) {
      // check whether the road has been already listed or not.
      boolean alreadyListed = false;
      for (CombiningLinks links : linksList) {
        if (Arrays.asList(links.midLinks).contains(road)) {
          alreadyListed = true;
          break;
        }
      }
      if (alreadyListed) {
        continue;
      }
      
      // detect links that starts at the road.
      CombiningLinks newLinks = detectCombineTarget(road);
      if (newLinks == null) {
        continue;
      }
      linksList.add(newLinks);
    }
    return linksList;
  }
}
