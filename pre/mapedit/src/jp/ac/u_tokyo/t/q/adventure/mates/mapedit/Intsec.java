package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;
import java.awt.Dimension;
import java.awt.Insets;
import java.awt.Rectangle;
import java.io.Serializable;
import java.util.ArrayList;
import java.util.Collection;
import java.util.Iterator;

import javax.swing.ImageIcon;

public class Intsec implements Serializable {
  private static final long serialVersionUID = 1L;
  // Label types
	public static final int INTSEC_LT_NORMAL = 0;
	public static final int INTSEC_LT_SELECT = 1;
	public static final int INTSEC_LT_DEST = 2;
	public static final int INTSEC_LT_NUM = 3;
	public static final int INTSEC_LT_NOCHANGE = -1;
	public static final int INTSEC_LABELSIZE = 16;
	public static final int INTSEC_LABELSIZE_H = (INTSEC_LABELSIZE / 2);

	public static final int ROAD_MAX = 10; // Maximum number of connected roads.If the value is too large, the MATES solver cannot load the data.

	// Label image ID, Adding for error, Adding for before drag, Adding for clear, Total numbers, None
	public static final int LPID_ADD_CLEAR = INTSEC_LT_NUM;
	public static final int LPID_ADD_ERROR = (LPID_ADD_CLEAR * 2);
	public static final int LPID_ADD_DRAGPREV = (LPID_ADD_ERROR * 2); // This should be always at last
	public static final int LPID_ALL = (LPID_ADD_DRAGPREV * 2);
	public static final int LPID_NONE = -1;

	// Error type (bit floag)
	public static final int ERROR_NONE = 0x0000; // No errors
	public static final int ERROR_ROAD_NONE = 0x0001; // No roads
	public static final int ERROR_ROAD_OVERMAX = 0x0002; // Greater than maximum number of connected roads.
	public static final int ERROR_LANE_ROAD2 = 0x0004; // Invalid 2-lanes road
	public static final int ERROR_LANE_STRAIGHT = 0x0008; // Invalid straight road. Lane number decreasing is greater than 3. It needs an intersection file.

	int _intsecId; // Intersection ID
	double _mapX, _mapY, _mapZ; // Map position
	int _error; // Error type
	int _labelType; // Label tyupe
	int _firstIntsecIdCon; // First connected intersection ID
	IntsecLabel _pLabelPicture; // Label to display image

	INTSEC_ROADMAP _roadMap = new INTSEC_ROADMAP(); // Ordered hash map for road . Connected intersection ID and road information.
	INTSEC_ANGLEMAP _angleMap = new INTSEC_ANGLEMAP(); // Ordered hash map for angle. Angle and Connected intersection ID. The elements are ordered in counter clock wise.

	private IntsecShape _intsecShape = null;
	private IntsecDirection _intsecDir = null; // This means "Intersection Direction", NOT "Directory". The variable name should be changed to "IntsecDirection".
	private IntsecLanes _intsecLanes = null;

	public Intsec(int id) {
		_intsecId = id;
		_mapX = _mapY = _mapZ = 0;
		_error = ERROR_NONE;
		_labelType = INTSEC_LT_NORMAL;
		_pLabelPicture = null;
		_firstIntsecIdCon = Map.MAP_NOID;
	}

	/**
	 * Terminates this object
	 */
	public void terminate() {
		if (_pLabelPicture != null){
			_pLabelPicture.terminate();
			//_pLabelPicture = null;
			class TerminatePanelPictureTask implements Task {
				Intsec target;
				IntsecLabel labelPicture;
				TerminatePanelPictureTask (Intsec target, IntsecLabel labelPicture) {
					this.target = target;
					this.labelPicture = labelPicture;
				}
				@Override
				public void redo() {
					target._pLabelPicture = null;
				}
				@Override
				public void undo() {
					target._pLabelPicture = labelPicture;
				}
			};
			Task terminatePanelPictureTask = new TerminatePanelPictureTask (this, _pLabelPicture);
			terminatePanelPictureTask.redo();
			OperationManager.getInstance().addTask(terminatePanelPictureTask);
		}
	}

	/**
	 * Debug trace
	 */
	public void debugTrace() {
		// qDebug("Intsec::DebugTrace id=%d, map=(%d, %d, %d)", _intsecId,
		// (int)_mapX, (int)_mapY, (int)_mapZ);
		//for (Integer key : _roadMap.keySet()) {
			// qDebug("Intsec::DebugTrace id=%d, roadId=%d", _intsecId, key);
		//}
	}

	/**
	 * Gets intersection ID
	 * @return
	 */
	public int getIntsecId() {
		return _intsecId;
	}

	/**
	 * Sets map position
	 * @param mx
	 * @param my
	 * @param mz
	 */
	public void setMapPos(double mx, double my, double mz) {
		class IntsecSetMapPosTask implements Task {
			protected Intsec target;
			protected double mx;
			protected double my;
			protected double mz;
			protected double prevX;
			protected double prevY;
			protected double prevZ;

			protected IntsecSetMapPosTask(Intsec target, double mx, double my, double mz) {
				this.target = target;
				this.mx = mx;
				this.my = my;
				this.mz = mz;
			}
			@Override
			public void redo() {
				this.prevX = this.target._mapX;
				this.prevY = this.target._mapY;
				this.prevZ = this.target._mapZ;
				this.target._mapX = this.mx;
				this.target._mapY = this.my;
				this.target._mapZ = this.mz;
			}
			@Override
			public void undo() {
				this.target._mapX = this.prevX;
				this.target._mapY = this.prevY;
				this.target._mapZ = this.prevZ;
			}
		};
		Task task = new IntsecSetMapPosTask(this, mx, my, mz);
		task.redo();
		OperationManager.getInstance().addTask(task);
	}

	/**
	 * Gets coordinate X of map position
	 * @return coordinate X of map position
	 */
	public double getMapPosX() {
		return _mapX;
	}
	/**
	 * Gets coordinate Y of map position
	 * @return coordinate Y of map position
	 */
	public double getMapPosY() {
		return _mapY;
	}
	/**
	 * Gets coordinate Z of map position
	 * @return coordinate Z of map position
	 */
	public double getMapPosZ() {
		return _mapZ;
	}

	/**
	 * Copies map position
	 * @param pIntsecSource
	 */
	public void copyMapPos(Intsec pIntsecSource) {
		_mapX = pIntsecSource._mapX;
		_mapY = pIntsecSource._mapY;
		_mapZ = pIntsecSource._mapZ;
	}
	/**
	 * Checks error. If it has error, returns true. Error state will be reflected to label appearance.
	 * @return
	 */
	public boolean checkError() {
		RefObject<Iterator<Double>> ami = new RefObject<Iterator<Double>>(null);
		Road pRoad;
		int intsecType, intsecTypeCon, i, j, k, l;
		ArrayList<Road> pRoads = new ArrayList<Road>();
		ArrayList<Integer> intsecTypes = new ArrayList<Integer>();
		ArrayList<Integer> intsecIdCons = new ArrayList<Integer>();
		ArrayList<Double> angleRoads = new ArrayList<Double>();
		ArrayList<Integer> straightRoads = new ArrayList<Integer>();
		double angleSum, angleStraight, angleStraightMin;

		int error = ERROR_NONE;

		if (_roadMap.size() > ROAD_MAX)
			error = error | ERROR_ROAD_OVERMAX;
		else if (_roadMap.size() == 0)
			error = error | ERROR_ROAD_NONE;

		if (_roadMap.size() >= 2) {
			// qDebug("road %d", _roadMap.size());
			pRoad = nextRoadByAngle(ami, true);
			while (pRoad != null) {
				intsecType = pRoad.getIntsecType(_intsecId);
				// Q_ASSERT(intsecType != ROAD_IT_NONE);
				if (intsecType == Road.ROAD_IT_SMALL)
					intsecTypeCon = Road.ROAD_IT_LARGE;
				else
					intsecTypeCon = Road.ROAD_IT_SMALL;
				pRoads.add(pRoad);
				intsecTypes.add(intsecType);
				intsecIdCons.add(pRoad.getIntsec(intsecTypeCon).getIntsecId());
				// qDebug("Intsec::checkError road %d-%d", _intsecId, pRoad.getIntsec(intsecTypeCon).getIntsecId());
				pRoad = nextRoadByAngle(ami);
			}
			if (_roadMap.size() == 2) {
				if (check2LaneError(pRoads.get(0), pRoads.get(1), intsecTypes
						.get(0).intValue(), intsecTypes.get(1).intValue())
						|| check2LaneError(pRoads.get(1), pRoads.get(0),
								intsecTypes.get(1).intValue(),
								intsecTypes.get(0).intValue()))
					error = error | ERROR_LANE_ROAD2;
			} else {
				// qDebug("Intsec::checkError many roads");
				for (i = 0; i < intsecIdCons.size(); i++) {
					j = (i + intsecIdCons.size() + 1)
							% intsecIdCons.size();
					angleRoads.add(getRoadAngle(intsecIdCons.get(i),
							intsecIdCons.get(j), true));
					straightRoads.add(-1);
				}
				for (i = 0; i < intsecIdCons.size(); i++) {
					angleSum = 0;
					angleStraightMin = 1000;
					for (j = 1; j < intsecIdCons.size(); j++) {
						k = (i + j - 1 + intsecIdCons.size())
								% intsecIdCons.size();
						l = (i + j + intsecIdCons.size())
								% intsecIdCons.size();
						angleSum += angleRoads.get(k);
						angleStraight = Math.abs(angleSum - Math.PI);
						if (angleStraightMin > angleStraight) {
							angleStraightMin = angleStraight;
							straightRoads.set(i, l);
						}
					}
				}
				for (i = 0; i < intsecIdCons.size(); i++) {
					j = straightRoads.get(i);
					// Q_ASSERT(j >= 0);
					if (straightRoads.get(j) == i) {
						// Reverse case will be checked later. So we have to do it once.
						if (checkStraightError(pRoads.get(i), pRoads.get(j),
								intsecTypes.get(i), intsecTypes.get(j)))
							error = error | ERROR_LANE_STRAIGHT;
					}
				}
			}
		}
		
		class ErrorSetTask implements Task {
			protected Intsec target;
			protected int value;
			protected int prevValue;
			protected ErrorSetTask (Intsec target, int value) {
				this.target = target;
				this.value = value;
			}
			@Override
			public void redo() {
				this.prevValue = this.target._error;
				this.target._error = this.value;
			}
			@Override
			public void undo() {
				this.target._error = this.prevValue;
			}
		};
		Task task = new ErrorSetTask (this, error);
		task.redo();
		OperationManager.getInstance().addTask(task);
		
		// qDebug("Intsec::checkError error 0x%x", _error);
		return (_error != ERROR_NONE);
	}

	/**
	 * Checks error of 2-lanes road. If it has error, return true.
	 * @param pRoad1
	 * @param pRoad2
	 * @param intsecType1
	 * @param intsecType2
	 * @return
	 */
	private boolean check2LaneError(Road pRoad1, Road pRoad2, int intsecType1, int intsecType2) {
		// qDebug("check 2 lane %d %d - %d", _intsecId,
		// pRoad1.getIntsec(ROAD_IT_REVERSE(intsecType1)).getIntsecId(),
		// pRoad2.getIntsec(ROAD_IT_REVERSE(intsecType2)).getIntsecId());
		if (pRoad1.getLane(intsecType1, Road.ROAD_LT_OUT) > pRoad2.getLane(
				intsecType2, Road.ROAD_LT_IN)) {
			// qDebug("error 1");
			return true;
		} else if (pRoad1.getLane(intsecType1, Road.ROAD_LT_OUT) == 0
				&& pRoad2.getLane(intsecType2, Road.ROAD_LT_IN) >= 1) {
			// qDebug("error 2");
			return true;
		}
		return false;
	}

	/**
	 * Checks error of straight road. If it has error, return true.
	 * @param pRoad1
	 * @param pRoad2
	 * @param intsecType1
	 * @param intsecType2
	 * @return
	 */
	private boolean checkStraightError(Road pRoad1, Road pRoad2,
			int intsecType1, int intsecType2) {
		// qDebug("check straight %d %d(%d) - %d(%d)", _intsecId,
		// pRoad1.getIntsec(ROAD_IT_REVERSE(intsecType1)).getIntsecId(),
		// pRoad1.getLane(intsecType1, ROAD_LT_OUT),
		// pRoad2.getIntsec(ROAD_IT_REVERSE(intsecType2)).getIntsecId(),
		// pRoad2.getLane(intsecType2, ROAD_LT_IN));
		if (pRoad1.getLane(intsecType1, Road.ROAD_LT_OUT) > pRoad2.getLane(intsecType2, Road.ROAD_LT_IN) + 2) {
			// qDebug("error");
			return true;
		}
		return false;
	}

	/**
	 * Return error state (Error check is not done in this method)
	 * @return
	 */
	public boolean isError() {
		return (_error != ERROR_NONE);
	}

	/**
	 * Gets error message (It may be multiple lines)
	 * @param pMessage
	 */
	public void getErrorMessage(RefObject<String> pMessage) {
		pMessage.value = "";
		if ((_error & ERROR_ROAD_NONE) != ERROR_NONE)
			pMessage.value += "There are no sections.\n";
		if ((_error & ERROR_ROAD_OVERMAX) != ERROR_NONE)
			pMessage.value += "There are too many sections.\n";
		if ((_error & ERROR_LANE_ROAD2) != ERROR_NONE)
			pMessage.value += "Number of lanes in 2-deg intersection is invalid.\n";
		if ((_error & ERROR_LANE_STRAIGHT) != ERROR_NONE)
			pMessage.value += "Intersection file is needed due to invalid numbers of straight lanes.\n";
	}

	/**
	 * Shows a label
	 */
	public void showLabel() {
		showLabel(INTSEC_LT_NOCHANGE, false);
	}

	public void showLabel(int lt) {
		showLabel(lt, false);
	}

	public void showLabel(int lt, boolean dragPrev) {
		MapFrame pmf = MapEdit.app.getMapFrame();

		if (lt != INTSEC_LT_NOCHANGE) {
			class LabelTypeSetTask implements Task {
				protected Intsec target;
				protected int value;
				protected int prevValue;
				
				protected LabelTypeSetTask (Intsec target, int value) {
					this.target = target;
					this.value = value;
				}
				@Override
				public void redo () {
					this.prevValue = this.target._labelType;
					this.target._labelType = this.value;
				}
				@Override
				public void undo () {
					this.target._labelType = this.prevValue;
				}
			};
			Task labelTypeSetTask = new LabelTypeSetTask (this, lt);
			labelTypeSetTask.redo();
			OperationManager.getInstance().addTask(labelTypeSetTask);
		}
		// Q_ASSERT(0<=_labelType&&_labelType<=INTSEC_LT_NUM);

		// qDebug("Intsec::showLabel (%d, %d) id=%d type=%d",
		// pmf.getViewY(_mapX) - INTSEC_LABELSIZE_H,
		// pmf.getViewY(_mapY) - INTSEC_LABELSIZE_H, _intsecId, _labelType);
		if (_pLabelPicture == null){
			class LabelPictureCreateTask implements Task {
				protected Intsec target;
				protected MapFrame pmf;
				protected IntsecLabel newIntsecLabel;
				protected IntsecLabel prevIntsecLabel;
				
				protected LabelPictureCreateTask (Intsec target, MapFrame pmf) {
					this.target = target;
					this.pmf = pmf;
					this.newIntsecLabel = null;
				}
				@Override
				public void redo () {
					if(this.newIntsecLabel==null) {
						this.newIntsecLabel = new IntsecLabel(this.target._intsecId);
					}
					this.pmf.add(this.newIntsecLabel);
					this.prevIntsecLabel = this.target._pLabelPicture;
					this.target._pLabelPicture = this.newIntsecLabel;
				}
				@Override
				public void undo () {
					this.target._pLabelPicture = this.prevIntsecLabel;
					this.pmf.remove(this.newIntsecLabel);
				}
			}
			Task labelPictureCreateTask = new LabelPictureCreateTask (this, pmf);
			labelPictureCreateTask.redo();
			OperationManager.getInstance().addTask(labelPictureCreateTask);
		}
		_pLabelPicture.setLabelPixmap(_labelType, _error != ERROR_NONE, dragPrev);
		class LabelPictureSetBoundTask implements Task {
			protected Intsec target;
			protected Rectangle bounds;
			protected Rectangle prevBounds;
			protected LabelPictureSetBoundTask (Intsec target, MapFrame pmf) {
				this.target = target;
				Dimension size = this.target._pLabelPicture.getPreferredSize();
				Insets insets = pmf.getInsets();
				this.bounds = new Rectangle();
				this.bounds.setBounds(insets.left + pmf.getViewX(_mapX) - INTSEC_LABELSIZE_H, insets.top + pmf.getViewY(_mapY) - INTSEC_LABELSIZE_H, size.width, size.height);;
			}
			@Override
			public void redo () {
				this.prevBounds = _pLabelPicture.getBounds();
				_pLabelPicture.setBounds(this.bounds);
			}
			@Override
			public void undo () {
				_pLabelPicture.setBounds(this.prevBounds);
			}
		};
		Task labelPictureSetBoundTask = new LabelPictureSetBoundTask (this, pmf);
		labelPictureSetBoundTask.redo();
		OperationManager.getInstance().addTask(labelPictureSetBoundTask);
		
		_pLabelPicture.repaint();
	}

	/**
	 * Deletes a label
	 */
	public void hideLabel() {
		MapFrame pmf = MapEdit.app.getMapFrame();
		if (_pLabelPicture != null){
			//pmf.remove(_pLabelPicture);
			class LabelPictureRemoveTask implements Task {
				protected MapFrame target;
				protected IntsecLabel pLabelPicture;
				
				protected LabelPictureRemoveTask (MapFrame target, IntsecLabel pLabelPicture) {
					this.target = target;
					this.pLabelPicture = pLabelPicture;
				}
				@Override
				public void redo () {
					this.target.remove(this.pLabelPicture);
				}
				@Override
				public void undo () {
					this.target.add(this.pLabelPicture);
				}
			};
			Task labelPictureRemoveTask = new LabelPictureRemoveTask (pmf, _pLabelPicture);
			labelPictureRemoveTask.redo();
			OperationManager.getInstance().addTask(labelPictureRemoveTask);
			
			_pLabelPicture.terminate();
		}
		
		// _pLabelPicture = null;
		class LabelPictureSetTask implements Task {
			protected Intsec target;
			protected IntsecLabel value;
			protected IntsecLabel prevValue;
			
			protected LabelPictureSetTask (Intsec target, IntsecLabel value) {
				this.target = target;
				this.value = value;
			}
			@Override
			public void redo () {
				this.prevValue = this.target._pLabelPicture;
				this.target._pLabelPicture = this.value;
			}
			@Override
			public void undo () {
				this.target._pLabelPicture = this.prevValue;
			}
		};
		Task labelPictureSetTask = new LabelPictureSetTask (this, null);
		labelPictureSetTask.redo();
		OperationManager.getInstance().addTask(labelPictureSetTask);
	}
	/**
	 * Returns X coordinate of a label. For image processing.
	 * @return
	 */
	public int getLabelPosX() {
		return _pLabelPicture.getX();
	}
	/**
	 * Returns Y coordinate of a label. For image processing.
	 * @return
	 */
	public int getLabelPosY() {
		return _pLabelPicture.getY();
	}
	/**
	 * Gets image of label
	 * @return
	 */
	public ImageIcon getPixmapLabel() {
		if (_pLabelPicture == null)
			showLabel();
		return (ImageIcon)_pLabelPicture.getIcon();
	}

	/**
	 * Gets first connected intersection ID. If it has no road, returns no-id (NOID).
	 * @return
	 */
	public int getFirstIntsecIdCon() {
		return _firstIntsecIdCon;
	}

	/**
	 * Sets first connected intersection ID. You should not set no-ID (NOID) with this method.
	 * @param intsecIdCon
	 */
	public void setFirstIntsecIdCon(int intsecIdCon){
		class FirstIntsecIdConSetTask implements Task {
			protected Intsec target;
			protected int intsecIdCon;
			protected int prevIntsecIdCon;
			protected FirstIntsecIdConSetTask(Intsec target, int intsecIdCon) {
				this.target = target;
				this.intsecIdCon = intsecIdCon;
			}
			@Override
			public void redo() {
				this.prevIntsecIdCon = this.target._firstIntsecIdCon;
				this.target._firstIntsecIdCon = this.intsecIdCon;
			}
			@Override
			public void undo() {
				this.target._firstIntsecIdCon = this.prevIntsecIdCon;
			}
		};
		Task firstIntsecIdConSetTask = new FirstIntsecIdConSetTask(this, intsecIdCon);
		firstIntsecIdConSetTask.redo();
		OperationManager.getInstance().addTask(firstIntsecIdConSetTask);
	}
	/**
	 * Adds road
	 * @param intsecIdCon
	 * @param pRoad
	 */
	public void addRoad(int intsecIdCon, Road pRoad) {
		// If ID is duplicated, error occurred. If there is no first intersection, it will be set.
		// qDebug("Intsec::addRoad %d-%d", _intsecId, intsecIdCon);
		//Road road = _roadMap.get(new Integer(intsecIdCon));
		// Q_ASSERT(rmi==_roadMap.end());
		class RoadMapPutTask implements Task {
			protected Intsec target;
			protected int intsecIdCon;
			protected Road pRoad;
			protected IntsecShape intsecShape;
			protected IntsecDirection intsecDirection;
			protected IntsecLanes intsecLanes;
			
			protected RoadMapPutTask(Intsec target, int intsecIdCon, Road pRoad) {
				this.target = target;
				this.intsecIdCon = intsecIdCon;
				this.pRoad = pRoad;
				this.intsecShape = (target._intsecShape==null) ? null : new IntsecShape(target._intsecShape);
				this.intsecDirection = (target._intsecDir==null) ? null : new IntsecDirection(target._intsecDir);
				this.intsecLanes = (target._intsecLanes==null) ? null : new IntsecLanes(target._intsecLanes);
			}
			@Override
			public void redo() {
				this.target._roadMap.put(this.intsecIdCon, this.pRoad);
				this.target._intsecShape = null;
				this.target._intsecDir = null;
				this.target._intsecLanes = null;
			}
			@Override
			public void undo() {
				this.target._roadMap.remove(this.intsecIdCon);
				this.target._intsecShape = (this.intsecShape==null) ? null : new IntsecShape(this.intsecShape);
				this.target._intsecDir = (this.intsecDirection==null) ? null : new IntsecDirection(this.intsecDirection);
				this.target._intsecLanes = (this.intsecLanes==null) ? null : new IntsecLanes(this.intsecLanes);
			}
		};
		Task roadMapPutTask = new RoadMapPutTask(this, intsecIdCon, pRoad);
		roadMapPutTask.redo();
		OperationManager.getInstance().addTask(roadMapPutTask);
		
		if (_firstIntsecIdCon == Map.MAP_NOID) {
			class FirstIntsecIdConChangeTask implements Task {
				protected Intsec target;
				protected int intsecIdCon;
				protected int prevValue;
				
				protected FirstIntsecIdConChangeTask(Intsec target, int intsecIdCon) {
					this.target = target;
					this.intsecIdCon = intsecIdCon;
				}
				@Override
				public void redo() {
					this.prevValue = this.target._firstIntsecIdCon;
					this.target._firstIntsecIdCon = this.intsecIdCon;
				}
				@Override
				public void undo() {
					this.target._firstIntsecIdCon = this.prevValue;
				}
			};
			Task firstIntsecIdConChangeTask = new FirstIntsecIdConChangeTask(this, intsecIdCon);
			firstIntsecIdConChangeTask.redo();
			OperationManager.getInstance().addTask(firstIntsecIdConChangeTask);
		}
	}

	/**
	 * Gets road. If there is no road, return null.
	 * @param intsecIdCon
	 * @return
	 */
	public Road getRoad(int intsecIdCon) {
		// qDebug("Intsec::getRoad %d-%d", _intsecId, intsecIdCon);
		Road road = _roadMap.get(new Integer(intsecIdCon));
		if (road == null)
			return null;

		// qDebug("Intsec::getRoad not null end %d-%d", _intsecId, intsecIdCon);
		return road;
	}
	/**
	 * Gets the number of roads
	 * @return
	 */
	public int getRoadNum() {
		return _roadMap.size();
	}
	/**
	 * Gets next road. If "first" is true, return a first road of the list. If there is no road, return null.
	 * @param prmi
	 * @return
	 */
	public Road nextRoad(RefObject<Iterator<Integer>> prmi) {
		return nextRoad(prmi, false, null);
	}
	public Road nextRoad(RefObject<Iterator<Integer>> prmi, boolean first) {
		return nextRoad(prmi, first, null);
	}
	public Road nextRoad(RefObject<Iterator<Integer>> prmi, boolean first, RefObject<Integer> pIntsecIdCon) {
		if (first)
			prmi.value = _roadMap.keySet().iterator();

		if (!prmi.value.hasNext()) {
			if (pIntsecIdCon != null)
				pIntsecIdCon.value = Map.MAP_NOID;
			return null;
		}

		Integer key = prmi.value.next();
		if (pIntsecIdCon != null)
			pIntsecIdCon.value = key;

		return _roadMap.get(key);
	}
	
	public Collection<Road> getRoads() {
	  Collection<Road> roads = null;
	  if (_roadMap != null) {
	    roads = _roadMap.values();
	  }
    return roads;
  }
	
	/**
	 * Deletes road. If there is no road, nothing will be occurred.
	 * @param intsecIdCon
	 */
	public void deleteRoad(int intsecIdCon) {
		// Deletes from ordered hash map. The object will be deleted in Map object. Sets first connected intersection ID.
		// qDebug("Intsec::deleteRoad %d-%d", _intsecId, intsecIdCon);
		Road road = _roadMap.get(new Integer(intsecIdCon));
		if (road != null) {
			//_roadMap.remove(new Integer(intsecIdCon));
			class RoadMapRemoveTask implements Task {
				protected Intsec target;
				protected int targetIntsecIdCon;
				protected Road targetRoad;
				protected IntsecShape intsecShape;
				protected IntsecDirection intsecDirection;
				protected IntsecLanes intsecLanes;

				protected RoadMapRemoveTask(Intsec target, int targetIntsecIdCon, Road targetRoad) {
					this.target = target;
					this.targetIntsecIdCon = targetIntsecIdCon;
					this.targetRoad = targetRoad;
					this.intsecShape = (target._intsecShape==null) ? null : new IntsecShape(target._intsecShape);
					this.intsecDirection = (target._intsecDir==null) ? null : new IntsecDirection(target._intsecDir);
					this.intsecLanes = (target._intsecLanes==null) ? null : new IntsecLanes(target._intsecLanes);
				}
				@Override
				public void redo () {
					this.target._roadMap.remove(new Integer(targetIntsecIdCon));
					this.target._intsecShape = null;
					this.target._intsecDir = null;
					this.target._intsecLanes = null;
				}
				@Override
				public void undo () {
					target._roadMap.put(new Integer(targetIntsecIdCon), targetRoad);
					//target._intsecShape = new IntsecShape(targeIntsecShape);
					this.target._intsecShape = (this.intsecShape==null) ? null : new IntsecShape(this.intsecShape);
					this.target._intsecDir = (this.intsecDirection==null) ? null : new IntsecDirection(this.intsecDirection);
					this.target._intsecLanes = (this.intsecLanes==null) ? null : new IntsecLanes(this.intsecLanes);
				}
			};
			Task roadMapRemoveTask = new RoadMapRemoveTask (this, intsecIdCon, road);
			roadMapRemoveTask.redo();
			OperationManager.getInstance().addTask(roadMapRemoveTask);

			if (intsecIdCon == _firstIntsecIdCon) {
//				if (!_roadMap.isEmpty())
//					_firstIntsecIdCon = _roadMap.firstKey().intValue();
//				else
//					_firstIntsecIdCon = Map.MAP_NOID;
				class UpdateFirstIntsecIdConTask implements Task {
					Intsec target;
					int oldValue;
					int newValue;
					protected UpdateFirstIntsecIdConTask (Intsec target, int oldValue, int newValue) {
						this.target = target;
						this.oldValue = oldValue;
						this.newValue = newValue;
					}
					@Override
					public void redo () {
						target._firstIntsecIdCon = newValue;
					}
					@Override
					public void undo () {
						target._firstIntsecIdCon = oldValue;
					}
				};
				Task updateFirstIntsecIdConTask =
				 (!_roadMap.isEmpty()) ?
					new UpdateFirstIntsecIdConTask (this, _firstIntsecIdCon, _roadMap.firstKey().intValue())
				:
					new UpdateFirstIntsecIdConTask (this, _firstIntsecIdCon, Map.MAP_NOID);
				updateFirstIntsecIdConTask.redo();
				OperationManager.getInstance().addTask(updateFirstIntsecIdConTask);
			}
		}
	}
	/**
	 * Gets road angle. Counter clock wise or absolute value. Z coordinate is ignored.
	 * @param intsecIdSource
	 * @param intsecIdDest
	 * @return
	 */
	private double getRoadAngle(int intsecIdSource, int intsecIdDest) {
		return getRoadAngle(intsecIdSource, intsecIdDest, false);
	}

	// Follow this graph's roads, even while a different map is displayed.
	private Intsec neighbor(int id) {
		Road road = getRoad(id);
		return road.getIntsec(road.getIntsecType(id));
	}

	private double getRoadAngle(int intsecIdSource, int intsecIdDest,
			boolean absolute) {
		Intsec pIntsecSource;
		Intsec pIntsecDest;
		AmuVector vectorSource = new AmuVector();
		AmuVector vectorDest = new AmuVector();
		double angle;

		pIntsecSource = neighbor(intsecIdSource);
		pIntsecDest = neighbor(intsecIdDest);
		// Q_ASSERT(pIntsecSource != null && pIntsecDest != null);
		vectorSource.setXYZ(pIntsecSource.getMapPosX() - _mapX,
				pIntsecSource.getMapPosY() - _mapY, 0);
		vectorDest.setXYZ(pIntsecDest.getMapPosX() - _mapX,
				pIntsecDest.getMapPosY() - _mapY, 0);
		angle = -vectorSource.calcAngle(vectorDest); // Clock wise -> Conter clock wise
		if (angle < 0) {
			if (!absolute)
				angle = 2 * Math.PI + angle;
			else
				angle = -angle;
		}
		return angle;
	}
	/**
	 * Gets next road along with an angle. If "first" is true, returns first road in list. If there is no road, returns null.<br />
	 * From first of the list in counter clock wise. You should call this method immediately after angle calculation.<br />
	 * If angles are same, returns road in ascending order (except in case getting first road).
	 * @param pami
	 * @return
	 */
	public Road nextRoadByAngle(RefObject<Iterator<Double>> pami) {
		return nextRoadByAngle(pami, false, null);
	}

	public Road nextRoadByAngle(RefObject<Iterator<Double>> pami, boolean first) {
		return nextRoadByAngle(pami, first, null);
	}

	public Road nextRoadByAngle(RefObject<Iterator<Double>> pami, boolean first, RefObject<Integer> pIntsecIdCon) {
		if (first) {
			_angleMap.clear();
			if (_firstIntsecIdCon != Map.MAP_NOID) {
				_angleMap.put(0.0, _firstIntsecIdCon);
				for (Integer key : _roadMap.keySet()) {
					if (key.intValue() != _firstIntsecIdCon)
						_angleMap.put(getRoadAngle(_firstIntsecIdCon, key.intValue()), key.intValue());
				}
			}
			pami.value = _angleMap.keySet().iterator();
		}

		if (!pami.value.hasNext()) {
			if (pIntsecIdCon != null)
				pIntsecIdCon.value = Map.MAP_NOID;
			return null;
		}

		Double keyPami = pami.value.next();
		if (pIntsecIdCon != null)
			pIntsecIdCon.value = _angleMap.get(keyPami);
		Road pRoad = _roadMap.get(_angleMap.get(keyPami));
		// Q_ASSERT(rmi != _roadMap.end());
		// qDebug("Intsec::nextRoadByAngle %d %d %f", _intsecId, (*pami).second, (*pami).first);
		return pRoad;
	}
	public IntsecShape getIntsecShape() {
		return _intsecShape;
	}
	public void setIntsecShape(IntsecShape intsecShape) {
		class SetIntsecShapeTask implements Task {
			protected Intsec target;
			protected IntsecShape oldIntsecShape = null;
			protected IntsecShape newIntsecShape;
			protected SetIntsecShapeTask (Intsec target, IntsecShape intsecShape) {
				this.target = target;
				if(target._intsecShape != null) {
					this.oldIntsecShape = new IntsecShape(target._intsecShape);
				}
				this.newIntsecShape = intsecShape;
			}
			@Override
			public void redo() {
				this.target._intsecShape = this.newIntsecShape;
			}
			@Override
			public void undo() {
				this.target._intsecShape = this.oldIntsecShape;
			}
		};
		Task task = new SetIntsecShapeTask (this, intsecShape);
		task.redo();
		OperationManager.getInstance().addTask(task);
	}
	public void deleteIntsecShape() {
		class DeleteIntsecShapeTask implements Task {
			protected Intsec target;
			protected IntsecShape intsecShape;
			protected IntsecDirection intsecDirection;
			protected IntsecLanes intsecLanes;

			protected DeleteIntsecShapeTask(Intsec target) {
				this.target = target;
				this.intsecShape = (target._intsecShape==null) ? null : new IntsecShape(target._intsecShape);
				this.intsecDirection = (target._intsecDir==null) ? null : new IntsecDirection(target._intsecDir);
				this.intsecLanes = (target._intsecLanes==null) ? null : new IntsecLanes(target._intsecLanes);
			}
			@Override
			public void redo () {
				this.target._intsecShape = null;
				this.target._intsecDir = null;
				this.target._intsecLanes = null;
			}
			@Override
			public void undo () {
				this.target._intsecShape = (this.intsecShape==null) ? null : new IntsecShape(this.intsecShape);
				this.target._intsecDir = (this.intsecDirection==null) ? null : new IntsecDirection(this.intsecDirection);
				this.target._intsecLanes = (this.intsecLanes==null) ? null : new IntsecLanes(this.intsecLanes);
				
			}
		};
		Task deleteIntsecShapeTask = new DeleteIntsecShapeTask (this);
		deleteIntsecShapeTask.redo();
		OperationManager.getInstance().addTask(deleteIntsecShapeTask);
	}
	
	/**
	 * Makes new intsecShape and return it.
	 * Note: The intsecShape will NOT be set to intsec by this method. Please set it by setIntsecShape() manually.
	 * @return
	 */
	public IntsecShape makeIntsecShape() {
		// get intersection's coordinate
		double[] o = new double[3];
		o[0] = getMapPosX();
		o[1] = getMapPosY();
		o[2] = getMapPosZ();
		
		IntsecShape intsecShape = new IntsecShape();
		
		// get all neighbor intersection's coordinates to set IntsecShape data
		RefObject<Iterator<Double>> iami = new RefObject<Iterator<Double>>(null);
		RefObject<Integer> intsecIdCon = new RefObject<Integer>(0);
		Road pRoad = nextRoadByAngle(iami, true, intsecIdCon);
		while (pRoad != null) {
			int intsecType = pRoad.getIntsecType(getIntsecId());
			
			int numInflowLanes = pRoad.getLane(intsecType, Road.ROAD_LT_OUT);
			int numOutflowLanes = pRoad.getLane(intsecType, Road.ROAD_LT_IN);
			
			Intsec oppositeIntsec = null;
			if(intsecType==Road.ROAD_IT_SMALL) {
				oppositeIntsec = pRoad.getIntsec(Road.ROAD_IT_LARGE);
			}else if(intsecType==Road.ROAD_IT_LARGE) {
				oppositeIntsec = pRoad.getIntsec(Road.ROAD_IT_SMALL);
			}else {
				continue;
			}
			
			int neighborId = oppositeIntsec.getIntsecId();
			double x = oppositeIntsec.getMapPosX();
			double y = oppositeIntsec.getMapPosY();
			double z = oppositeIntsec.getMapPosZ();
			intsecShape.add(neighborId, x-o[0], y-o[1], z-o[2], numInflowLanes+numOutflowLanes);
			
			pRoad = nextRoadByAngle(iami, false, intsecIdCon);
		}
		
		intsecShape.init();
		
		return intsecShape;
	}
	
	public void addDirectionLine(String line) {
		if(_intsecDir == null) {
			_intsecDir = new IntsecDirection();
		}
		_intsecDir.addDirection(line);
	}
	
	public String getDirectionLines() {
		if(_intsecDir == null) {
			return "";
		}
		return _intsecDir.toString();
	}
	
	public void addLanesLine(String line) {
		if(_intsecLanes == null) {
			_intsecLanes = new IntsecLanes();
		}
		_intsecLanes.addLaneConnectivity(line);
	}
	
	public String getLanesLines() {
		if(_intsecLanes == null) {
			return "";
		}
		return _intsecLanes.toString();
	}
	
  @Override
  public int hashCode() {
    /*	  
    final int prime = 31;
    int result = 1;
    result = prime * result + ((_angleMap == null) ? 0 : _angleMap.hashCode());
    result = prime * result + _error;
    result = prime * result + _firstIntsecIdCon;
    result = prime * result + _intsecId;
    result = prime * result + _labelType;
    long temp;
    temp = Double.doubleToLongBits(_mapX);
    result = prime * result + (int) (temp ^ (temp >>> 32));
    temp = Double.doubleToLongBits(_mapY);
    result = prime * result + (int) (temp ^ (temp >>> 32));
    temp = Double.doubleToLongBits(_mapZ);
    result = prime * result + (int) (temp ^ (temp >>> 32));
    result = prime * result + ((_pLabelPicture == null) ? 0 : _pLabelPicture.hashCode());
    result = prime * result + ((_roadMap == null) ? 0 : _roadMap.hashCode());
    return result;
	*/
	return _intsecId;
  }

  @Override
  public boolean equals(Object obj) {
    if (this == obj) return true;
    if (obj == null) return false;
    if (getClass() != obj.getClass()) return false;
    Intsec other = (Intsec) obj;
    if (_angleMap == null) {
      if (other._angleMap != null) return false;
    } else if (!_angleMap.equals(other._angleMap)) return false;
    if (_error != other._error) return false;
    if (_firstIntsecIdCon != other._firstIntsecIdCon) return false;
    if (_intsecId != other._intsecId) return false;

    //Undo操作ではIntsecの選択状態をリセットしないものと想定し、labelの違いを考慮しない。
    //if (_labelType != other._labelType) return false;
    //if (_pLabelPicture == null) {
    //  if (other._pLabelPicture != null) return false;
    //} else if (!_pLabelPicture.equals(other._pLabelPicture)) return false;
    
    if (Double.doubleToLongBits(_mapX) != Double.doubleToLongBits(other._mapX)) return false;
    if (Double.doubleToLongBits(_mapY) != Double.doubleToLongBits(other._mapY)) return false;
    if (Double.doubleToLongBits(_mapZ) != Double.doubleToLongBits(other._mapZ)) return false;
    if (_roadMap == null) {
      if (other._roadMap != null) return false;
    } else if (!_roadMap.equals(other._roadMap)) return false;
    return true;
  }
}
