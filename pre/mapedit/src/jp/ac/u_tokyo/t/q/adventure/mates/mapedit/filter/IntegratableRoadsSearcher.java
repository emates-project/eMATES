package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.filter;

import java.util.ArrayList;
import java.util.Collection;
import java.util.HashSet;
import java.util.Set;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapEdit;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.RefObject;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;

public class IntegratableRoadsSearcher implements Searcher {
  protected Map _map;
  protected Result _result;
  protected double _thresholdDistance;
  protected Intsec _triggerIntsec;
  
  public IntegratableRoadsSearcher(Map map, double thresholdDistance) {
    _map = map;
    _thresholdDistance = thresholdDistance;
    _triggerIntsec = null;
    _result = new Result();
  }
  
  public IntegratableRoadsSearcher(Map map, Intsec triggerIntsec, double thresholdDistance) {
    _map = map;
    _thresholdDistance = thresholdDistance;
    _triggerIntsec = triggerIntsec;
    _result = new Result();
  }
  
  public void search() {
    _searchImpl(false);
  }
  
  public void update() {
    _searchImpl(true);
  }
  
  private void _searchImpl(boolean toUpdate) {
    _result.clear();
    
    Set<Road> roadsToRemove = new HashSet<Road>();
    Set<Intsec> intsecsToRemove = new HashSet<Intsec>();
    Set<Road> roadsToAdd = new HashSet<Road>();
    Set<Intsec> intsecsToAdd = new HashSet<Intsec>();
    ArrayList<Road[]> integratableRoadPairs = _getIntegratableRoadPairs();
    
    // 削除すべきものと、それに付随して追加すべきものを求める
    for (int iRoadPair = 0; iRoadPair < integratableRoadPairs.size(); iRoadPair++) {
      Road road1 = integratableRoadPairs.get(iRoadPair)[0];
      Road road2 = integratableRoadPairs.get(iRoadPair)[1];
      int roadID1 = road1.getRoadId();
      int roadID2 = road2.getRoadId();
      int intsecTypeIn1 = _getIntsecTypeIn(road1);
      int intsecTypeOut2 = _getIntsecTypeOut(road2);
      int intsecTypeOut1 = _getIntsecTypeOut(road1);
      int intsecTypeIn2 = _getIntsecTypeIn(road2);
      int[][] intsecTypes = { { intsecTypeIn1, intsecTypeOut2 }, { intsecTypeOut1, intsecTypeIn2 } };
      Intsec intsecCon = null;
      Intsec[] newIntsecs = new Intsec[2];
      
      for (int iSide = 0; iSide < 2; iSide++) {
        Intsec intsec1 = road1.getIntsec(intsecTypes[iSide][0]);
        Intsec intsec2 = road2.getIntsec(intsecTypes[iSide][1]);
        Intsec newIntsec = null;
        if (toUpdate) {
          // intsec1とintsec2の中間地点に新たなノードを作成する
          newIntsec = _map.createIntsec();
          double mapPosX = (intsec1.getMapPosX() + intsec2.getMapPosX()) / 2;
          double mapPosY = (intsec1.getMapPosY() + intsec2.getMapPosY()) / 2;
          double mapPosZ = (intsec1.getMapPosZ() + intsec2.getMapPosZ()) / 2;
          newIntsec.setMapPos(mapPosX, mapPosY, mapPosZ);
          newIntsecs[iSide] = newIntsec;
          newIntsec.checkError();
          MapEdit.app.getMapFrame().changeShowSelect(Map.MAP_NOID, Map.MAP_NOID, Map.MAP_NOID, true);
          newIntsec.showLabel(Intsec.INTSEC_LT_NORMAL);
        }
        
        // intsec1とintsec2をつなぐリンクが存在する場合は先に削除する
        Road roadInCommon = _map.getRoad(intsec1.getIntsecId(), intsec2.getIntsecId());
        if (roadInCommon != null) {
          roadsToRemove.add(roadInCommon);
          if (toUpdate) {
            _map.deleteRoad(roadInCommon.getRoadId());
          }
        }
        
        // 交差点に接続されているRoadを検索する
        if (toUpdate) {
          ArrayList<Road> roads_intsec1 = new ArrayList<Road>(intsec1.getRoads());
          ArrayList<Integer> intsecIDCon_edited = new ArrayList<Integer>();
          
          for (int iRoad = 0; iRoad < roads_intsec1.size(); iRoad++) {
            intsecCon = null;
            
            Road road = roads_intsec1.get(iRoad);
            int roadID = road.getRoadId();
            
            if (road != null && roadID != roadID1 && roadID != roadID2) {
              intsecCon = _getIntsecCon(road, intsec1);
              _map.replaceRoad(intsec1, newIntsec, intsecCon);
              intsecIDCon_edited.add(intsecCon.getIntsecId());
            }
          }
          
          ArrayList<Road> roads_intsec2 = new ArrayList<Road>(intsec2.getRoads());
          for (int iRoad = 0; iRoad < roads_intsec2.size(); iRoad++) {
            intsecCon = null;
            
            Road road = roads_intsec2.get(iRoad);
            int roadID = road.getRoadId();
            
            if (road != null && roadID != roadID1 && roadID != roadID2) {
              intsecCon = _getIntsecCon(road, intsec2);
              if (!intsecIDCon_edited.contains(intsecCon.getIntsecId())) {
                _map.replaceRoad(intsec2, newIntsec, intsecCon);
              }
            }
          }
        }
        
        // Resultへ登録
        if (!_result.getIntsecsToRemove().contains(intsec1)) {
          intsecsToRemove.add(intsec1);
        }
        if (!_result.getIntsecsToRemove().contains(intsec2)) {
          intsecsToRemove.add(intsec2);
        }
      }
      // Resultへ登録
      if (!_result.getRoadsToRemove().contains(road1)) {
        roadsToRemove.add(road1);
      }
      if (!_result.getRoadsToRemove().contains(road2)) {
        roadsToRemove.add(road2);
      }
      
      if (toUpdate) {
        // 既存のノードとリンクを削除
        for (int iSide = 0; iSide < 2; iSide++) {
          _map.deleteIntsec(road1.getIntsec(intsecTypes[iSide][0]).getIntsecId());
          _map.deleteIntsec(road2.getIntsec(intsecTypes[iSide][1]).getIntsecId());
        }
        _map.deleteRoad(roadID1);
        _map.deleteRoad(roadID2);
        
        // 新しく作成した2つのノードを接続する
        if (newIntsecs[0] != null && newIntsecs[1] != null) {
          RefObject<Boolean> already = new RefObject<Boolean>(false);
          _map.createRoad(newIntsecs[0], newIntsecs[1], already);
        }
      }
    }
    
    _result.addIntsecsToAdd(intsecsToAdd);
    _result.addRoadsToAdd(roadsToAdd);
    _result.addIntsecsToRemove(intsecsToRemove);
    _result.addRoadsToRemove(roadsToRemove);
  }
  
  private double _calcDistance(Intsec intsec1, Intsec intsec2) {
    double xDiff = intsec1.getMapPosX() - intsec2.getMapPosX();
    double yDiff = intsec1.getMapPosY() - intsec2.getMapPosY();
    
    double distance = Math.sqrt(xDiff * xDiff + yDiff * yDiff);
    return distance;
  }
  
  private ArrayList<Road> _getOneWayRoads(Collection<Road> roads) {
    ArrayList<Road> oneWayRoads = new ArrayList<Road>();
    
    for (Road road : roads) {
      int nLanes_small_in = road.getLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_IN);
      int nLanes_large_out = road.getLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_OUT);
      int nLanes_large_in = road.getLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_IN);
      int nLanes_small_out = road.getLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_OUT);
      
      if ((nLanes_small_in == nLanes_large_out && nLanes_large_in == 0 && nLanes_small_out == 0)
          || (nLanes_large_in == nLanes_small_out && nLanes_small_in == 0 && nLanes_large_out == 0)) {
        oneWayRoads.add(road);
      }
    }
    
    return oneWayRoads;
  }
  
  private int _getIntsecTypeIn(Road road) {
    int intsecTypeIn = Road.ROAD_IT_NONE;
    int nLanes_small_in = road.getLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_IN);
    int nLanes_large_out = road.getLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_OUT);
    int nLanes_large_in = road.getLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_IN);
    int nLanes_small_out = road.getLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_OUT);
    
    if (nLanes_small_in == nLanes_large_out && nLanes_large_in == 0 && nLanes_small_out == 0) {
      intsecTypeIn = Road.ROAD_IT_SMALL;
    } else if (nLanes_large_in == nLanes_small_out && nLanes_small_in == 0 && nLanes_large_out == 0) {
      intsecTypeIn = Road.ROAD_IT_LARGE;
    }
    
    return intsecTypeIn;
  }
  
  private int _getIntsecTypeOut(Road road) {
    int intsecTypeOut = Road.ROAD_IT_NONE;
    int nLanes_small_in = road.getLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_IN);
    int nLanes_large_out = road.getLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_OUT);
    int nLanes_large_in = road.getLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_IN);
    int nLanes_small_out = road.getLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_OUT);
    
    if (nLanes_small_in == nLanes_large_out && nLanes_large_in == 0 && nLanes_small_out == 0) {
      intsecTypeOut = Road.ROAD_IT_LARGE;
    } else if (nLanes_large_in == nLanes_small_out && nLanes_small_in == 0 && nLanes_large_out == 0) {
      intsecTypeOut = Road.ROAD_IT_SMALL;
    }
    
    return intsecTypeOut;
  }
  
  private Intsec _getIntsecCon(Road road, Intsec intsec) {
    Intsec intsecCon = null;
    
    int nIntsecs = road.getIntsecNum();
    if (nIntsecs == 2) {
      if (road.getIntsec(Road.ROAD_IT_SMALL).equals(intsec)) {
        intsecCon = road.getIntsec(Road.ROAD_IT_LARGE);
      } else {
        intsecCon = road.getIntsec(Road.ROAD_IT_SMALL);
      }
    }
    
    return intsecCon;
  }
  
  private ArrayList<Road[]> _getIntegratableRoadPairs() {
    ArrayList<Road> oneWayRoads = _getOneWayRoads(_map.getAllRoads());
    ArrayList<Road[]> integratableRoadPairs = new ArrayList<Road[]>();
    
    if (_triggerIntsec != null) {
      ArrayList<Road> oneWayRoads_trigger = _getOneWayRoads(_triggerIntsec.getRoads());
      for (int i = 0; i < oneWayRoads_trigger.size(); i++) {
        Road road1 = oneWayRoads_trigger.get(i);
        int intsecTypeIn1 = _getIntsecTypeIn(road1);
        int intsecTypeOut1 = _getIntsecTypeOut(road1);
        Intsec inIntsec_road1 = road1.getIntsec(intsecTypeIn1);
        Intsec outIntsec_road1 = road1.getIntsec(intsecTypeOut1);

        for (int j = 0; j < oneWayRoads.size(); j++) {
          Road road2 = oneWayRoads.get(j);
          int intsecTypeIn2 = _getIntsecTypeIn(road2);
          int intsecTypeOut2 = _getIntsecTypeOut(road2);
          Intsec inIntsec_road2 = road2.getIntsec(intsecTypeIn2);
          Intsec outIntsec_road2 = road2.getIntsec(intsecTypeOut2);
          
          double distance1 = _calcDistance(inIntsec_road1, outIntsec_road2);
          if (distance1 < _thresholdDistance) {
            double distance2 = _calcDistance(outIntsec_road1, inIntsec_road2);
            if (distance2 < _thresholdDistance) {
              Road[] integratableRoadPair = new Road[2];
              integratableRoadPair[0] = road1;
              integratableRoadPair[1] = road2;
              integratableRoadPairs.add(integratableRoadPair);
              
              oneWayRoads_trigger.remove(i);
              oneWayRoads.remove(j);
              continue;
            }
          }
        }
      }
    } else {
      for (int i = 0; i < oneWayRoads.size(); i++) {
        Road road1 = oneWayRoads.get(i);
        int intsecTypeIn1 = _getIntsecTypeIn(road1);
        int intsecTypeOut1 = _getIntsecTypeOut(road1);
        Intsec inIntsec_road1 = road1.getIntsec(intsecTypeIn1);
        Intsec outIntsec_road1 = road1.getIntsec(intsecTypeOut1);

        for (int j = i + 1; j < oneWayRoads.size(); j++) {
          Road road2 = oneWayRoads.get(j);
          int intsecTypeIn2 = _getIntsecTypeIn(road2);
          int intsecTypeOut2 = _getIntsecTypeOut(road2);
          
          Intsec inIntsec_road2 = road2.getIntsec(intsecTypeIn2);
          Intsec outIntsec_road2 = road2.getIntsec(intsecTypeOut2);
          
          double distance1 = _calcDistance(inIntsec_road1, outIntsec_road2);
          if (distance1 < _thresholdDistance) {
            double distance2 = _calcDistance(outIntsec_road1, inIntsec_road2);
            if (distance2 < _thresholdDistance) {
              Road[] integratableRoadPair = new Road[2];
              integratableRoadPair[0] = road1;
              integratableRoadPair[1] = road2;
              integratableRoadPairs.add(integratableRoadPair);
              
              oneWayRoads.remove(j);
              continue;
            }
          }
        }
      }
    }
    return integratableRoadPairs;
  }
  
  public Result getResult() {
    return _result;
  }
  
}
