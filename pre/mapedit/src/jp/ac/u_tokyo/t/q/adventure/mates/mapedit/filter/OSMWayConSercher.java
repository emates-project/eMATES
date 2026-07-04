package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.filter;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collection;
import java.util.Iterator;
import java.util.List;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.CombiningLinks;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.RefObject;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;

public class OSMWayConSercher implements Searcher {
  protected Map _map;
  protected OSMWayConFilter _filter;
  protected Road _triggerRoad;
  protected ArrayList<CombiningLinks> _lsCombiningLinks;
  
  public OSMWayConSercher(Map map) {
    _map = map;
    _triggerRoad = null;
    _lsCombiningLinks = null;
    _filter = new OSMWayConFilter();
  }
  
  public OSMWayConSercher(Map map, int triggerRoadID) {
    _map = map;
    _triggerRoad = null;
    _lsCombiningLinks = null;
    _filter = new OSMWayConFilter();
    
    // trigger roadを抽出する
    RefObject<Iterator<Integer>> rmi = new RefObject<Iterator<Integer>>(null);
    Road tmpRoad;
    tmpRoad = _map.nextRoad(rmi, true);
    while (tmpRoad != null) {
      if (tmpRoad.getRoadId() == triggerRoadID) {
        _triggerRoad = tmpRoad;
      }
      tmpRoad = _map.nextRoad(rmi);
    }
  }
  
  public void search() {
    _lsCombiningLinks = new ArrayList<CombiningLinks>();
    
    if (_triggerRoad != null) {
      // _triggerRoadに関して検索
      CombiningLinks combiningLinks = _filter.detectCombineTarget(_triggerRoad);
      if (combiningLinks != null) {
        _lsCombiningLinks.add(combiningLinks);
      }
    } else {
      // 全検索
      List<CombiningLinks> lsCombiningLinks = _filter.detectAllCombineTargets();
      _lsCombiningLinks.addAll(lsCombiningLinks);
    }
  }
  
  public void update() {
    if (_lsCombiningLinks == null) {
      return;
    }
    
    Road[] roadsToRemove = null;
    Intsec[] intsecsToRemove = null;
    Intsec startIntsec = null;
    Intsec endIntsec = null;
    
    for (CombiningLinks combiningLinks : _lsCombiningLinks) {
      // Remove
      roadsToRemove = combiningLinks.midLinks;
      intsecsToRemove = combiningLinks.midNodes;
      
      if (roadsToRemove != null) {
        for (int iRoad = 0; iRoad < roadsToRemove.length; iRoad++) {
          int roadID = roadsToRemove[iRoad].getRoadId();
          _map.deleteRoad(roadID);
        }
      }
      if (intsecsToRemove != null) {
        for (int iIntsec = 0; iIntsec < intsecsToRemove.length; iIntsec++) {
          int intsecID = intsecsToRemove[iIntsec].getIntsecId();
          _map.deleteIntsec(intsecID);
        }
      }
      
      // Connect start and end nodes.
      // TODO 車線数の設定についてはつい実装が必要
      startIntsec = combiningLinks.startNode;
      endIntsec = combiningLinks.endNode;
      if (startIntsec != null && endIntsec != null) {
        RefObject<Boolean> already = new RefObject<Boolean>(false);
        _map.createRoad(startIntsec, endIntsec, already);
      }
    }
  }
  
  public Result getResult() {
    Result result = null;
    if (_lsCombiningLinks != null) {
      result = new Result();
      Road[] roads = null;
      Intsec[] intsecs = null;
      Collection<Road> roadsCollection = null;
      Collection<Intsec> intsecsCollection = null;
      
      for (CombiningLinks combiningLinks : _lsCombiningLinks) {
        roads = combiningLinks.midLinks;
        intsecs = combiningLinks.midNodes;
        
        if (roads != null) {
          roadsCollection = Arrays.asList(roads);
          result.addRoadsToRemove(roadsCollection);
        }
        if (intsecs != null) {
          intsecsCollection = Arrays.asList(intsecs);
          result.addIntsecsToRemove(intsecsCollection);
        }
      }
    }
    return result;
  }
}
