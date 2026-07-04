package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.io.Serializable;
import java.util.Arrays;

public class Road implements Serializable {
  private static final long serialVersionUID = 1L;
  // Intersection types
	public static final int ROAD_IT_SMALL = 0;  // ID small
	public static final int ROAD_IT_LARGE = 1;  // ID large
	public static final int ROAD_IT_NUM   = 2;  // Number of intrsection types
	public static final int ROAD_IT_NONE  = -1; // No Type

	// Road types
	public static final int ROAD_LT_OUT = 0; // Out from a road
	public static final int ROAD_LT_IN  = 1; // Enter into a road
	public static final int ROAD_LT_NUM = 2; // Number of road types

	public static final double LANE_WIDTH = 3.5;
	public static final double ROADSIDE_WIDTH = 1.0;
	public static final double WALK_WIDTH = 5.0;

	private static final int LANE_DEFAULT = 1;  // Default number of lanes
	private static final int MIN_DISTANCE = 30; // Minimum limited distance between intersections that are connected a road

	// Error type (bit flas)
	private static final int ERROR_NONE =              0x0000; // No error
	private static final int ERROR_DIST_SHORT =        0x0001; // Road length is less than minimum limited distance
	private static final int ERROR_LANE_NONE =         0x0002; // No lanes
	private static final int ERROR_LANE_ONESIDE_NONE = 0x0004; // One side lane is lacked
	private static final int ERROR_LANE_DIVIDE =       0x0008; // lane's dividings are too little

	private int         _roadId;                                   // Road ID
	private Intsec[]    _pIntsec = new Intsec[ROAD_IT_NUM];        // Intersections
	private int[][]     _lane = new int[ROAD_IT_NUM][ROAD_LT_NUM]; // Number of lanes
	private int         _error;                                    // Error type

	public Road(int roadId, Intsec pIntsec1, Intsec pIntsec2){
		//  qDebug("Road::Road %d %d-%d", roadId, pIntsec1.getIntsecId(), pIntsec2.getIntsecId());
	    _roadId = roadId;
	    if (pIntsec1.getIntsecId() < pIntsec2.getIntsecId())
	    {
	        _pIntsec[ROAD_IT_SMALL] = pIntsec1;
	        _pIntsec[ROAD_IT_LARGE] = pIntsec2;
	    }
	    else
	    {
	        _pIntsec[ROAD_IT_SMALL] = pIntsec2;
	        _pIntsec[ROAD_IT_LARGE] = pIntsec1;
	    }
	    _lane[ROAD_IT_SMALL][ROAD_LT_OUT] = _lane[ROAD_IT_SMALL][ROAD_LT_IN] =
	    _lane[ROAD_IT_LARGE][ROAD_LT_OUT] = _lane[ROAD_IT_LARGE][ROAD_LT_IN] = Road.LANE_DEFAULT;
	}

	/**
	 * Terminates this object
	 */
	public void terminate(){
		//if (_pLabelPicture != null)
        //    delete _pLabelPicture;
	}

	/**
	 * Debug trace
	 */
	public void debugTrace()
	{
	    /*
		qDebug("Road::debugTrace id=%d, lane=(%d(%d)<-%d(%d), %d(%d).%d(%d))",
	            _roadId, _pIntsec[ROAD_IT_SMALL].getIntsecId(), _lane[ROAD_IT_SMALL][ROAD_LT_OUT],
	                     _pIntsec[ROAD_IT_LARGE].getIntsecId(), _lane[ROAD_IT_LARGE][ROAD_LT_IN],
	                     _pIntsec[ROAD_IT_SMALL].getIntsecId(), _lane[ROAD_IT_SMALL][ROAD_LT_IN],
	                     _pIntsec[ROAD_IT_LARGE].getIntsecId(), _lane[ROAD_IT_LARGE][ROAD_LT_OUT] );
	    */
	}

	/**
	 * Gets the road ID
	 * @return
	 */
	public int getRoadId()
    {
        return _roadId;
    }

	/**
	 * Gets a intersection
	 * @param intsecType
	 * @return
	 */
	public Intsec getIntsec(int intsecType)
    {
        //Q_ASSERT(0 <= intsecType && intsecType < ROAD_IT_NUM);
        return _pIntsec[intsecType];
    }

	public int getIntsecNum () {
		return ROAD_IT_NUM;
	}

	/**
	 * Gets intesection type. If there is no intersection, returns ROAD_IT_NONE.
	 * @param intsecId
	 * @return
	 */
    public int getIntsecType(int intsecId)
    {
        if      (intsecId == _pIntsec[ROAD_IT_SMALL].getIntsecId())
            return ROAD_IT_SMALL;
        else if (intsecId == _pIntsec[ROAD_IT_LARGE].getIntsecId())
            return ROAD_IT_LARGE;
        else
            return ROAD_IT_NONE;
    }

    /**
     * Gets length of the road
     * @return
     */
    public double getDistance()
    {
        double  dx, dy, dz;
        dx = _pIntsec[ROAD_IT_SMALL].getMapPosX() - _pIntsec[ROAD_IT_LARGE].getMapPosX();
        dy = _pIntsec[ROAD_IT_SMALL].getMapPosY() - _pIntsec[ROAD_IT_LARGE].getMapPosY();
        dz = _pIntsec[ROAD_IT_SMALL].getMapPosZ() - _pIntsec[ROAD_IT_LARGE].getMapPosZ();
        return Math.sqrt(dx * dx + dy * dy + dz * dz);
    }

    /**
     * CHekcs error. If it has error, return true.
     * @return
     */
    public boolean checkError()
    {
        double   distance;

        _error = ERROR_NONE;

        distance = getDistance();
        if (distance < MIN_DISTANCE)
            _error = _error | ERROR_DIST_SHORT;
        if (_lane[ROAD_IT_SMALL][ROAD_LT_OUT] == 0 && _lane[ROAD_IT_SMALL][ROAD_LT_IN] == 0 &&
            _lane[ROAD_IT_LARGE][ROAD_LT_OUT] == 0 && _lane[ROAD_IT_LARGE][ROAD_LT_IN] == 0)
            _error = _error | ERROR_LANE_NONE;
        if ((_lane[ROAD_IT_SMALL][ROAD_LT_OUT] == 0 && _lane[ROAD_IT_LARGE][ROAD_LT_IN]  != 0) ||
            (_lane[ROAD_IT_SMALL][ROAD_LT_IN]  == 0 && _lane[ROAD_IT_LARGE][ROAD_LT_OUT] != 0) ||
            (_lane[ROAD_IT_LARGE][ROAD_LT_OUT] == 0 && _lane[ROAD_IT_SMALL][ROAD_LT_IN]  != 0) ||
            (_lane[ROAD_IT_LARGE][ROAD_LT_IN]  == 0 && _lane[ROAD_IT_SMALL][ROAD_LT_OUT] != 0))
            _error = _error | ERROR_LANE_ONESIDE_NONE;
        if ((_lane[ROAD_IT_SMALL][ROAD_LT_OUT] != _lane[ROAD_IT_LARGE][ROAD_LT_IN] &&
             _lane[ROAD_IT_SMALL][ROAD_LT_OUT] != _lane[ROAD_IT_LARGE][ROAD_LT_IN] + 1) ||
            (_lane[ROAD_IT_LARGE][ROAD_LT_OUT] != _lane[ROAD_IT_SMALL][ROAD_LT_IN] &&
             _lane[ROAD_IT_LARGE][ROAD_LT_OUT] != _lane[ROAD_IT_SMALL][ROAD_LT_IN] + 1))
            _error = _error | ERROR_LANE_DIVIDE;

    //  qDebug("Road::checkError id=%d, lane=(%d(%d)<-%d(%d), %d(%d).%d(%d)) distance=%f error=0x%x",
    //         _roadId, _pIntsec[ROAD_IT_SMALL].getIntsecId(), _lane[ROAD_IT_SMALL][ROAD_LT_OUT],
    //                  _pIntsec[ROAD_IT_LARGE].getIntsecId(), _lane[ROAD_IT_LARGE][ROAD_LT_IN],
    //                  _pIntsec[ROAD_IT_SMALL].getIntsecId(), _lane[ROAD_IT_SMALL][ROAD_LT_IN],
    //                  _pIntsec[ROAD_IT_LARGE].getIntsecId(), _lane[ROAD_IT_LARGE][ROAD_LT_OUT],
    //                  distance, _error);
        return (_error != ERROR_NONE);
    }

    /**
     * Return error state. Error is not checked in this method.
     * @return
     */
    public boolean isError()
    {
    	return (_error != ERROR_NONE);
    }

    /**
     * Gets error message. The message may be multiple lines.
     * @param pMessage
     */
    public void getErrorMessage(RefObject<String> pMessage)
    {
    	pMessage.value  = "";
        if ((_error & Road.ERROR_DIST_SHORT) != Road.ERROR_NONE)
        	pMessage.value += "Distance is too short.\n";
        if ((_error & ERROR_LANE_NONE) != Road.ERROR_NONE)
        	pMessage.value += "There are no lanes.\n";
        if ((_error & ERROR_LANE_ONESIDE_NONE) != Road.ERROR_NONE)
        	pMessage.value += "Either inflow or outflow lane is not enough.\n";
        if ((_error & ERROR_LANE_DIVIDE) != Road.ERROR_NONE)
        	pMessage.value += "Lane is not enough to devide.\n";
    }

    /**
     * Sets lane data. The data is not checked before setting.
     * @param intsecType
     * @param laneType
     * @param lane
     */
    public void setLane(int intsecType, int laneType, int lane)
    {
        //Q_ASSERT(0 <= intsecType && intsecType < ROAD_IT_NUM);
        //Q_ASSERT(0 <= laneType && laneType < ROAD_LT_NUM);
        class SetLaneTask implements Task {
            Road target;
            int intsecType;
            int laneType;
            int lane;
            int prevLane;
            SetLaneTask (Road target, int intsecType, int laneType, int lane) {
                this.target = target;
                this.intsecType = intsecType;
                this.laneType = laneType;
                this.lane = lane;
            }
            @Override
            public void redo() {
                this.prevLane = target._lane[this.intsecType][this.laneType];
                target._lane[this.intsecType][this.laneType] = this.lane;
            }
            @Override
            public void undo() {
                target._lane[this.intsecType][this.laneType] = this.prevLane;
            }
        };
        Task setLaneTask = new SetLaneTask (this, intsecType, laneType, lane);
        setLaneTask.redo();
        OperationManager.getInstance().addTask(setLaneTask);
    }
    /**
     * Gets lane data
     * @param intsecType
     * @param laneType
     * @return
     */
    public int  getLane(int intsecType, int laneType)
    {
    	//Q_ASSERT(0 <= intsecType && intsecType < ROAD_IT_NUM);
    	//Q_ASSERT(0 <= laneType && laneType < ROAD_LT_NUM);
        return _lane[intsecType][laneType];
    }
    /**
     * Sets 1 lane each way as lane data of the road
     */
    public void setLane2()
    {
        _lane[ROAD_IT_SMALL][ROAD_LT_OUT] = _lane[ROAD_IT_SMALL][ROAD_LT_IN] =
        _lane[ROAD_IT_LARGE][ROAD_LT_OUT] = _lane[ROAD_IT_LARGE][ROAD_LT_IN] = 1;
    }
    /**
     * Sets 2 lanes each way as lane data of the road
     */
    public void setLane4()
    {
        class SetLaneTask4 implements Task {
            Road target;
            int prevValues[] = new int[4];
            SetLaneTask4 (Road target) {
                this.target = target;
            }
            @Override
            public void redo() {
                this.prevValues[0] = this.target._lane[ROAD_IT_SMALL][ROAD_LT_OUT];
                this.prevValues[1] = this.target._lane[ROAD_IT_SMALL][ROAD_LT_IN];
                this.prevValues[2] = this.target._lane[ROAD_IT_LARGE][ROAD_LT_OUT];
                this.prevValues[3] = this.target._lane[ROAD_IT_LARGE][ROAD_LT_IN];
                this.target._lane[ROAD_IT_SMALL][ROAD_LT_OUT] =
                this.target._lane[ROAD_IT_SMALL][ROAD_LT_IN] =
                this.target._lane[ROAD_IT_LARGE][ROAD_LT_OUT] =
                this.target._lane[ROAD_IT_LARGE][ROAD_LT_IN] = 2;
            }
            @Override
            public void undo() {
                this.target._lane[ROAD_IT_SMALL][ROAD_LT_OUT] = this.prevValues[0];
                this.target._lane[ROAD_IT_SMALL][ROAD_LT_IN] = this.prevValues[1];
                this.target._lane[ROAD_IT_LARGE][ROAD_LT_OUT] = this.prevValues[2];
                this.target._lane[ROAD_IT_LARGE][ROAD_LT_IN] = this.prevValues[3];
            }
        };
        Task task = new SetLaneTask4 (this);
        task.redo();
        OperationManager.getInstance().addTask(task);
    }

    /**
     * Returns whether road is "1 lane each way"
     * @return
     */
    public boolean isLane2()
    {
        if (_lane[ROAD_IT_SMALL][ROAD_LT_OUT] == 1 &&
            _lane[ROAD_IT_SMALL][ROAD_LT_IN]  == 1 &&
            _lane[ROAD_IT_LARGE][ROAD_LT_OUT] == 1 &&
            _lane[ROAD_IT_LARGE][ROAD_LT_IN]  == 1)
            return true;
        else
            return false;
    }
    /**
     * Returns whether road is "2 lanes each way"
     * @return
     */
    public boolean isLane4()
    {
        if (_lane[ROAD_IT_SMALL][ROAD_LT_OUT] == 2 &&
            _lane[ROAD_IT_SMALL][ROAD_LT_IN]  == 2 &&
            _lane[ROAD_IT_LARGE][ROAD_LT_OUT] == 2 &&
            _lane[ROAD_IT_LARGE][ROAD_LT_IN]  == 2)
            return true;
        else
            return false;
    }
    /**
     * Returns whether road has "n lanes" (4 < n)
     * @return
     */
    public boolean isLaneOver4()
    {
        if (_lane[ROAD_IT_SMALL][ROAD_LT_OUT] + _lane[ROAD_IT_SMALL][ROAD_LT_IN] >= 4 &&
            _lane[ROAD_IT_LARGE][ROAD_LT_OUT] + _lane[ROAD_IT_LARGE][ROAD_LT_IN] >= 4)
            return true;
        else
            return false;
    }
    /**
     * Copy lane data from another road
     * @param pRoadSource
     */
    public void copyLane(Road pRoadSource)
    {
    	for (int i=0; i < pRoadSource._lane.length; i++) {
    		System.arraycopy(pRoadSource._lane[i], 0, _lane[i], 0, pRoadSource._lane[i].length);
    	}
    }

    @Override
    public int hashCode() {
      /*        
      final int prime = 31;
      int result = 1;
      result = prime * result + _error;
      result = prime * result + Arrays.deepHashCode(_lane);
      result = prime * result + Arrays.hashCode(_pIntsec);
      result = prime * result + _roadId;
      return result;
      */
      return _roadId;
    }

    @Override
    public boolean equals(Object obj) {
      if (this == obj) return true;
      if (obj == null) return false;
      if (getClass() != obj.getClass()) return false;
      Road other = (Road) obj;
      if (_error != other._error) return false;
      if (!Arrays.deepEquals(_lane, other._lane)) return false;

      //if (!Arrays.equals(_pIntsec, other._pIntsec)) return false;
      if (_pIntsec.length != other._pIntsec.length) {
        return false;
      } else {
        for (int i = 0; i < _pIntsec.length; i++) {
          if (_pIntsec[i].getIntsecId() != other._pIntsec[i].getIntsecId()) return false;
        }
      }

      if (_roadId != other._roadId) return false;
      return true;
    }
}
