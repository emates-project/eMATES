package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;
import java.io.Serializable;
import java.util.ArrayList;
import java.util.Collection;
import java.util.Iterator;
import java.util.Map.Entry;

// Key can not be custom class because it should be computable. So we use road ID as key and set intersection id hash-map to intersection side.
// Both hash-maps have references to road class. But has-map is master and intersection is served.

// New ID should not be null but be limited by maximum number because it may be easy to handling. The IDs ordering by creation date-time.

public class Map implements Serializable {
  private static final long serialVersionUID = 1L;

  public static final int MAP_NOID = -1; // No ID
	public static final int MAP_INTSEC_ID_MIN = 0; // Minimum intersection ID (Limited by MATES)
	public static final int MAP_INTSEC_ID_MAX = 999999; // Maximum intersection ID (Limited by MATES)

	private static final int ROAD_ID_MIN = 0; // Minimum road ID

	private IntsecCommon _pIntsecCommon; // Data that are common used by Intersection
	private MAP_INTSECMAP _intsecMap = new MAP_INTSECMAP(); // Intersection hash-map (Intersection ID and Intersection information)
	private MAP_ROADMAP _roadMap = new MAP_ROADMAP(); // Road hash-map (Road ID and Road information)

	public Map() {
		_pIntsecCommon = null;
	}

	/**
	 * Terminates this object
	 */
	public void terminate() {
		if (_pIntsecCommon!=null)
			_pIntsecCommon.terminate();
		deleteAll();
	}

	public void init() {
		_pIntsecCommon = new IntsecCommon();
	}

	/**
	 * Whether there is data or not
	 * @return
	 */
	public boolean isNoData()
	{
		return (_intsecMap.size() == 0);
	}

	/**
	 * Gets number of intersection
	 * @return
	 */
	public int getIntsecNum()
	{
		return _intsecMap.size();
	}

	public Collection<Intsec> getAllIntsecs () {
		return _intsecMap.values();
	}

	public Collection<Road> getAllRoads () {
		return _roadMap.values();
	}

	/**
	 * Sets center coordinate
	 * @param mapX
	 * @param mapY
	 * @param mapZ
	 */
	public void setCenter(double mapX, double mapY, double mapZ) {
		Intsec pIntsec;

		for (Intsec value : _intsecMap.values()) {
			pIntsec = value;
			pIntsec.setMapPos(pIntsec.getMapPosX() - mapX, pIntsec.getMapPosY()
					- mapY, pIntsec.getMapPosZ() - mapZ);
		}
	}

	// Install a validated graph while keeping this map and its UI resources.
	void replaceContents(Map loaded) {
		deleteAll();
		_intsecMap = loaded._intsecMap;
		_roadMap = loaded._roadMap;
	}

	/**
	 * Deletes all intersections and roads
	 */
	public void deleteAll() {
		Iterator<Integer> it;

		it = _intsecMap.keySet().iterator();
        while (it.hasNext()) {
        	Integer key = it.next();
            _intsecMap.get(key).terminate();
        }
		_intsecMap.clear();


		it = _roadMap.keySet().iterator();
        while (it.hasNext()) {
        	Integer key = it.next();
        	_roadMap.get(key).terminate();
        }
		_roadMap.clear();
	}

	/**
	 * Debug trace
	 */
	public void debugTrace() {
		for (Intsec pIntsec : _intsecMap.values()) {
			pIntsec.debugTrace();
		}
		for (Road pRoad : _roadMap.values()) {
			pRoad.debugTrace();
		}
	}

	/**
	 * Gets common data for intersection
	 * @return
	 */
	public IntsecCommon getIntsecCommon() {
		// Q_ASSERT(_pIntsecCommon!=null);
		return _pIntsecCommon;
	}

	public Intsec createIntsec() {
		return createIntsec(MAP_NOID);
	}

	public Intsec createIntsec(int intsecId) {
		if (intsecId == MAP_NOID) {
			intsecId = MAP_INTSEC_ID_MIN;
			if (_intsecMap.size() != 0) {
				Entry<Integer, Intsec> e = _intsecMap.lastEntry();
				intsecId = e.getKey().intValue() + 1;
			}
			if (intsecId > MAP_INTSEC_ID_MAX)
				return null;
		} else {
			if (_intsecMap.get(intsecId) != null)
				return null;
		}

		// qDebug("Map::createIntsec %d", intsecId);
		class MapCreateIntsecTask implements Task {
			Map target;
			int intsecId;
			Intsec pNewIntsec;
			MapCreateIntsecTask (Map target, int intsecId) {
				this.target = target;
				this.intsecId = intsecId;
				this.pNewIntsec = null;
			}
			public void redo() {
				if(this.pNewIntsec == null) {
					this.pNewIntsec = new Intsec(this.intsecId);
				}
				this.target._intsecMap.put(new Integer(this.intsecId), this.pNewIntsec);
			}
			public void undo() {
				this.target._intsecMap.remove(new Integer(this.intsecId));
			}
		};
		Task task = new MapCreateIntsecTask (this, intsecId);
		task.redo();
		OperationManager.getInstance().addTask(task);

		return _intsecMap.get(new Integer(intsecId));
	}

	/**
	 * Makes intersection and gets it.
	 * If ID is not specified, current maximum ID + 1 is used as ID.
	 * If ID is too large or already exists, returns null.
	 * If There is no intersection, return null.
	 * @param intsecId
	 * @return
	 */
	public Intsec getIntsec(int intsecId) {
		// qDebug("Map::getIntsec %d", intsecId);
		return _intsecMap.get(new Integer(intsecId));
	}

	/**
	 * Gets next intersection. If "first" is true, return first intersection in a list. If there is no intersection, returns null.
	 * @param pimi
	 * @return
	 */
	public Intsec nextIntsec(RefObject<Iterator<Integer>> pimi) {
		return nextIntsec(pimi, false);
	}

	public Intsec nextIntsec(RefObject<Iterator<Integer>> pimi, boolean first) {
		if (first)
			pimi.value = _intsecMap.keySet().iterator();

		if (!pimi.value.hasNext())
			return null;

		return _intsecMap.get(pimi.value.next());
	}

	/**
	 * Deletes intersection. Connected roads are also seleted. If there is no intersection, do nothing.
	 * @param intsecId
	 */
	public void deleteIntsec(int intsecId) {
		Intsec pIntsec;
		RefObject<Iterator<Integer>> irmi = new RefObject<Iterator<Integer>>(null);
		Road pRoad;
		ArrayList<Integer> deleteRoadId = new ArrayList<Integer>();
		int i;

		// qDebug("Map::deleteIntsec %d", intsecId);
		pIntsec = _intsecMap.get(intsecId);
		if (pIntsec == null) {
			return;
		}

		// Deletes at a time later because deletes connection information at deleteing roads
		pRoad = pIntsec.nextRoad(irmi, true);
		while (pRoad != null) {
			deleteRoadId.add(pRoad.getRoadId());
			pRoad = pIntsec.nextRoad(irmi);
		}
		for (i = 0; i < (int) deleteRoadId.size(); i++) {
			deleteRoad(deleteRoadId.get(i));
		}

		pIntsec.terminate();

		//_intsecMap.remove(intsecId);
		class IntsecMapRemoveTask implements Task {
			protected Map targetMap;
			protected int targetIntsecId;
			protected Intsec targetIntsec;

			protected IntsecMapRemoveTask (Map targetMap, int targetIntsecId, Intsec targetIntsec) {
				this.targetMap = targetMap;
				this.targetIntsecId = targetIntsecId;
				this.targetIntsec = targetIntsec;
			}
			public void redo () {
				targetMap._intsecMap.remove(intsecId);
			}
			public void undo () {
				targetMap._intsecMap.put(targetIntsecId, targetIntsec);
			}
		};
		Task intsecMapRemoveTask = new IntsecMapRemoveTask (this, intsecId, pIntsec);
		intsecMapRemoveTask.redo();
		OperationManager.getInstance().addTask(intsecMapRemoveTask);
	};

	/**
	 * Changes intersection ID. Cannot use existing ID.
	 * Giving intersection will be changed and returned. Giving intersection can not be used any more.
	 * @note Warning: This operation means topological changing.
	 * @param pIntsec
	 * @param newIntsecId
	 * @return
	 */
	public Intsec changeIntsecId(Intsec pIntsec, int newIntsecId) {
		Intsec pIntsecNew;
		Intsec pIntsecCon;
		RefObject<Iterator<Integer>> irmi = new RefObject<Iterator<Integer>>(null);
		Road pRoad;
		int firstIntsecIdCon;
		RefObject<Integer> intsecIdCon = new RefObject<Integer>(0);

		firstIntsecIdCon = pIntsec.getFirstIntsecIdCon();
		pIntsecNew = createIntsec(newIntsecId);
		// Q_ASSERT(pIntsecNew != null);
		pIntsecNew.copyMapPos(pIntsec);
		pRoad = pIntsec.nextRoad(irmi, true, intsecIdCon);
		while (pRoad != null) {
			pIntsecCon = getIntsec(intsecIdCon.value);
			// Q_ASSERT(pIntsecCon != null);
			replaceRoad(pIntsec, pIntsecNew, pIntsecCon);
			pRoad = pIntsec.nextRoad(irmi, false, intsecIdCon);
		}
		if (firstIntsecIdCon != MAP_NOID)
			pIntsecNew.setFirstIntsecIdCon(firstIntsecIdCon);
		deleteIntsec(pIntsec.getIntsecId());
		return pIntsecNew;
	};

	/**
	 * Makes road and gets it. If the road already exists, returns it.
	 * @param pIntsec1
	 * @param pIntsec2
	 * @param pAlready
	 * @return
	 */
	public Road createRoad(Intsec pIntsec1, Intsec pIntsec2, RefObject<Boolean> pAlready) {
		Road pRoad;
		int roadId;

		// qDebug("Map::createRoad %d-%d", pIntsec1.getIntsecId(),
		// pIntsec2.getIntsecId());
		pRoad = getRoad(pIntsec1.getIntsecId(), pIntsec2.getIntsecId());
		if (pRoad != null) {
			pAlready.value = true;
			return pRoad;
		}
		pAlready.value = false;
		roadId = ROAD_ID_MIN;
		if (_roadMap.size() != 0) {
			Entry<Integer, Road> e = _roadMap.lastEntry();
			roadId = e.getKey().intValue() + 1;
		}

		// Q_ASSERT(roadId <= ROAD_ID_MAX);
		// qDebug("Map::createRoad %d", roadId);
		class RoadMapPutTask implements Task {
			protected Map targetMap;
			protected int roadId;
			protected Intsec pIntsec1;
			protected Intsec pIntsec2;
			protected Road newRoad;

			protected RoadMapPutTask(Map targetMap, int roadId, Intsec pIntsec1, Intsec pIntsec2) {
				this.targetMap = targetMap;
				this.roadId = roadId;
				this.pIntsec1 = pIntsec1;
				this.pIntsec2 = pIntsec2;
				this.newRoad = null;
			}
			public void redo() {
				if(this.newRoad==null) {
					this.newRoad = new Road(this.roadId, this.pIntsec1, this.pIntsec2);
				}
				this.targetMap._roadMap.put(new Integer(this.roadId), this.newRoad);
			}
			public void undo() {
				this.targetMap._roadMap.remove(new Integer(this.roadId));
			}
		};
		Task task = new RoadMapPutTask(this, roadId, pIntsec1, pIntsec2);
		task.redo();
		OperationManager.getInstance().addTask(task);

		pRoad = _roadMap.get(new Integer(roadId));

		pIntsec1.addRoad(pIntsec2.getIntsecId(), pRoad);
		pIntsec2.addRoad(pIntsec1.getIntsecId(), pRoad);
		return pRoad;
	};

	/**
	 * Gets road. If there is no road, returns null.
	 * @param intsecId1
	 * @param intsecId2
	 * @return
	 */
	public Road getRoad(int intsecId1, int intsecId2) {
		Intsec pIntsec;

		// qDebug("Map::getRoad %d-%d", intsecId1, intsecId2);
		pIntsec = getIntsec(intsecId1);
		if (pIntsec != null)
			return pIntsec.getRoad(intsecId2);

		// qDebug("Map::getRoad null end %d-%d", intsecId1, intsecId2);
		return null;
	};

	/**
	 * Gets next road. If "first" is true, returns first road in a list. If there is no road, return null.
	 * @param prmi
	 * @return
	 */
	public Road nextRoad(RefObject<Iterator<Integer>> prmi) {
		return nextRoad(prmi, false);
	};

	public Road nextRoad(RefObject<Iterator<Integer>> prmi, boolean first) {
		if (first)
			prmi.value = _roadMap.keySet().iterator();

		if (!prmi.value.hasNext())
			return null;

		return _roadMap.get(prmi.value.next());
	};

	/**
	 * Deletes the road. If there is no road, do nothing.
	 * @param roadId
	 */
	public void deleteRoad(int roadId) {
		Road pRoad;
		Intsec pIntsec1;
		Intsec pIntsec2;

		pRoad = _roadMap.get(new Integer(roadId));
		if (pRoad != null) {
			pIntsec1 = pRoad.getIntsec(Road.ROAD_IT_SMALL);
			pIntsec2 = pRoad.getIntsec(Road.ROAD_IT_LARGE);
			// qDebug("Map::deleteRoad %d %d-%d 0x%x",
			// roadId, pIntsec1.getIntsecId(), pIntsec2.getIntsecId(), pRoad);
			pIntsec1.deleteRoad(pIntsec2.getIntsecId());
			pIntsec2.deleteRoad(pIntsec1.getIntsecId());

			//_roadMap.remove(new Integer(roadId));
			class RoadMapRemoveTask implements Task {
				protected Map targetMap;
				protected int targetRoadId;
				protected Road targetRoad;
				protected RoadMapRemoveTask (Map targetMap, int targetRoadId, Road targetRoad) {
					this.targetMap = Map.this;
					this.targetRoadId = roadId;
					this.targetRoad = targetRoad;
				}
				public void redo () {
					targetMap._roadMap.remove(new Integer(this.targetRoadId));
				}
				public void undo () {
					targetMap._roadMap.put(targetRoadId, targetRoad);
				}
			};
			Task roadMapRemoveTask = new RoadMapRemoveTask (this, roadId, pRoad);
			roadMapRemoveTask.redo();
			OperationManager.getInstance().addTask(roadMapRemoveTask);
		}
		// qDebug("Map::deleteRoad end %d", roadId);
	}

	/**
	 * Replace a intersection of a road. Returns the road after replacing operation.
	 * @note Warning: This operation means topological changing.
	 * @param pIntsec
	 * @param pIntsecNew
	 * @param pIntsecCon
	 * @return
	 */
	public Road replaceRoad(Intsec pIntsec, Intsec pIntsecNew, Intsec pIntsecCon) {
		RefObject<Boolean> already = new RefObject<Boolean>(false);
		Road pRoad;
		Road pRoadNew;

		pRoad = pIntsec.getRoad(pIntsecCon.getIntsecId());
		// Q_ASSERT(pRoad!=null);
		pRoadNew = createRoad(pIntsecCon, pIntsecNew, already);
		// Q_ASSERT(!already);
		pRoadNew.copyLane(pRoad);
		if (pIntsecCon.getFirstIntsecIdCon() == pIntsec.getIntsecId())
			pIntsecCon.setFirstIntsecIdCon(pIntsecNew.getIntsecId());
		deleteRoad(pRoad.getRoadId());
		return pRoadNew;
	}

  @Override
  public int hashCode() {
    final int prime = 31;
    int result = 1;
    result = prime * result + ((_intsecMap == null) ? 0 : _intsecMap.hashCode());
    result = prime * result + ((_pIntsecCommon == null) ? 0 : _pIntsecCommon.hashCode());
    result = prime * result + ((_roadMap == null) ? 0 : _roadMap.hashCode());
    return result;
  }

  @Override
  public boolean equals(Object obj) {
    if (this == obj) return true;
    if (obj == null) return false;
    if (getClass() != obj.getClass()) return false;
    Map other = (Map) obj;
    if (_intsecMap == null) {
      if (other._intsecMap != null) return false;
    } else if (!_intsecMap.equals(other._intsecMap)) return false;
    if (_roadMap == null) {
      if (other._roadMap != null) return false;
    } else if (!_roadMap.equals(other._roadMap)) return false;
    return true;
  }
}
