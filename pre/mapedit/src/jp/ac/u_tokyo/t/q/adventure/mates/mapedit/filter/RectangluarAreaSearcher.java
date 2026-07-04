package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.filter;

import java.awt.geom.Rectangle2D;
import java.util.ArrayList;
import java.util.Collection;
import java.util.Iterator;
import java.util.List;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapEdit;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.RefObject;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;

public class RectangluarAreaSearcher implements Searcher {
	/** 
	 * If true, the items in the rectangle will be matches. other, the items outside the rectangle will be matches.  
	 */
	private boolean _isInside = true; 
	private Rectangle2D.Double _rectangluarArea = new Rectangle2D.Double();
	private Result _result = new Result();
	
	@Override
	public void search() throws SearchException {
		Map map = MapEdit.app.getMap();

		// Search intersections in rectangluar area.
		List<Intsec> intsecs = new ArrayList<Intsec>();
		RefObject<Iterator<Integer>> itIntsec = new RefObject<Iterator<Integer>>(null);
		Intsec intsec = map.nextIntsec(itIntsec, true);
		if (_isInside) {
			while (intsec != null) {
				if( isOverlapped(intsec.getMapPosX(), intsec.getMapPosY(), _rectangluarArea) ){
					intsecs.add(intsec);
				}
				intsec = map.nextIntsec(itIntsec);
			}
		} else {
			while (intsec != null) {
				if( !isOverlapped(intsec.getMapPosX(), intsec.getMapPosY(), _rectangluarArea) ){
					intsecs.add(intsec);
				}
				intsec = map.nextIntsec(itIntsec);
			}
		}

		List<Road> roads = new ArrayList<Road>();
		RefObject<Iterator<Integer>> rmi = new RefObject<Iterator<Integer>>(null);
		Road road = map.nextRoad(rmi, true);
		if (_isInside) {
			while (road != null) {
				Intsec intsecSmall = road.getIntsec(Road.ROAD_IT_SMALL);
				Intsec intsecLarge = road.getIntsec(Road.ROAD_IT_LARGE);
				// if BOTH end-points are in rectangluar area, the road is match.
				if( isOverlapped(intsecSmall.getMapPosX(), intsecSmall.getMapPosY(), _rectangluarArea) && 
					isOverlapped(intsecLarge.getMapPosX(), intsecLarge.getMapPosY(), _rectangluarArea) ){
						roads.add(road);
				}
				road = map.nextRoad(rmi);
			}
		} else {
			while (road != null) {
				Intsec intsecSmall = road.getIntsec(Road.ROAD_IT_SMALL);
				Intsec intsecLarge = road.getIntsec(Road.ROAD_IT_LARGE);
				// if BOTH end-points are in rectangluar area, the road is match.
				if( (!isOverlapped(intsecSmall.getMapPosX(), intsecSmall.getMapPosY(), _rectangluarArea)) || 
					(!isOverlapped(intsecLarge.getMapPosX(), intsecLarge.getMapPosY(), _rectangluarArea)) ){
						roads.add(road);
				}
				road = map.nextRoad(rmi);
			}
		}
		
		_result = new Result();
		_result.addIntsecsToRemove(intsecs);
		_result.addRoadsToRemove(roads);
	}

	@Override
	public Result getResult() {
		return _result;
	}
	
	public void update() {
	  Map map = MapEdit.app.getMap();
    Collection<Intsec> intsecs = _result.getIntsecsToRemove();
    Collection<Road> roads = _result.getRoadsToRemove();
    
    new BulkRemoveFilter().bulkRemove(map, intsecs, roads);
	}

	public RectangluarAreaSearcher(double x, double y, double width, double height, boolean isInside){
		_rectangluarArea.setRect(x, y, width, height);
		_isInside = isInside;
	}

	/**
	 * Check wether a point (x, y) is overlapped with rectangle.
	 * @param x X-coordinate of point
	 * @param y Y-coordinate of point
	 * @param rectangle Tested rectangle object
	 * @return If overlapped, return true. Other, return false.
	 */
	private boolean isOverlapped(double x, double y, Rectangle2D.Double rectangle){
		double minX = rectangle.x;
		double maxX = rectangle.x + rectangle.width;
		if (maxX < minX) {
			double temp = minX;
			minX = maxX;
			maxX = temp;
		}

		double minY = rectangle.y;
		double maxY = rectangle.y + rectangle.height;
		if (maxY < minY) {
			double temp = minY;
			minY = maxY;
			maxY = temp;
		}

		if (minX <= x && x <= maxX) {
			if (minY <= y && y <= maxY) {
				return true;
			}
		}
		return false;
	}
}
