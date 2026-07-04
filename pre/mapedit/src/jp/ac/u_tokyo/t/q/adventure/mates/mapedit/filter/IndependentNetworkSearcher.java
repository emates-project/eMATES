package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.filter;

import java.util.Collection;
import java.util.HashSet;
import java.util.Set;
import java.util.Stack;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapEdit;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;

public class IndependentNetworkSearcher implements Searcher {
  protected Map map;
  protected Intsec triggerIntsec;
  
  protected Result result;
  
  public IndependentNetworkSearcher(Map map, Intsec triggerIntsec) {
    this.map = map;
    this.triggerIntsec = triggerIntsec;
    
    result = new Result();
  }
  
  public Result getResult() {
    return result;
  }
  
  public void search() {
    result.clear();
    
    Set<Intsec> untouchedIntsecs = new HashSet<Intsec>(map.getAllIntsecs());
    Set<Road> untouchedRoads = new HashSet<Road>(map.getAllRoads());
    
    Stack<Intsec> intsecStack = new Stack<>();
    Stack<Road> roadStack = new Stack<>();
    
    intsecStack.push(triggerIntsec);
    untouchedIntsecs.remove(triggerIntsec);
    
    while (!intsecStack.isEmpty() || !roadStack.isEmpty()) {
      while (!intsecStack.isEmpty()) {
        Intsec target = intsecStack.pop();
        Collection<Road> roads = target.getRoads();
        
        for (Road road : roads) {
          if (road != null) {
            if (untouchedRoads.contains(road)) {
              untouchedRoads.remove(road);
              roadStack.push(road);
            }
          }
        }
      }
      
      while (!roadStack.isEmpty()) {
        Road target = roadStack.pop();
        int nIntsecs = target.getIntsecNum();
        
        for (int i = 0; i < nIntsecs; i++) {
          Intsec intsec = target.getIntsec(i);
          if (intsec != null) {
            if (untouchedIntsecs.contains(intsec)) {
              untouchedIntsecs.remove(intsec);
              intsecStack.push(intsec);
            }
          }
        }
      }
    }
    
    result.addIntsecsToRemove(untouchedIntsecs);
    result.addRoadsToRemove(untouchedRoads);
  }
  
  public void update() {
    Map map = MapEdit.app.getMap();
    Collection<Intsec> intsecs = result.getIntsecsToRemove();
    Collection<Road> roads = result.getRoadsToRemove();
    
    new BulkRemoveFilter().bulkRemove(map, intsecs, roads);
  }
}
