package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.Set;

public class IntsecShape {
	private final double INTSEC_RADIUS = 5.0;
	private final double LANE_WIDTH = 2.5;

	private class ConnectedRoad {
		public ConnectedRoad(double vx, double vy, double vz, int totalNumLanes) {
			this.vx = vx;
			this.vy = vy;
			this.vz = vz;
			this.totalNumLanes = totalNumLanes;

			// vecA･vecB == 0, |vecA| == 1, |vecB| == 1
			double[] vecA = { vx, vy };
			double[] vecB = new double[2];
			if(Math.abs(vecA[1]) < Double.MIN_VALUE) {
				vecB[0] = 0;
				vecB[1] = 1;
			}else {
				vecB[0] = 1;
				vecB[1] = -vecA[0] / vecA[1];
			}

			double size;
			size = Math.sqrt(vecA[0] * vecA[0] + vecA[1] * vecA[1]);
			vecA[0] /= size;
			vecA[1] /= size;
			size = Math.sqrt(vecB[0] * vecB[0] + vecB[1] * vecB[1]);
			vecB[0] /= size;
			vecB[1] /= size;

			double harfOfRoadWidth = LANE_WIDTH * totalNumLanes / 2.0;

			this.cornerA[0] = INTSEC_RADIUS * vecA[0] + harfOfRoadWidth * vecB[0];
			this.cornerA[1] = INTSEC_RADIUS * vecA[1] + harfOfRoadWidth * vecB[1];
			this.cornerA[2] = 0.0;

			this.cornerB[0] = INTSEC_RADIUS * vecA[0] - harfOfRoadWidth * vecB[0];
			this.cornerB[1] = INTSEC_RADIUS * vecA[1] - harfOfRoadWidth * vecB[1];
			this.cornerB[2] = 0.0;

			double cross = this.cornerA[0] * this.cornerB[1] - this.cornerA[1] * this.cornerB[0];
			if(cross < 0) {
				// swap corner A and cornerB to become A->B Counter-clockwise
				double tempX = this.cornerA[0];
				double tempY = this.cornerA[1];
				double tempZ = this.cornerA[2];

				this.cornerA[0] = this.cornerB[0];
				this.cornerA[1] = this.cornerB[1];
				this.cornerA[2] = this.cornerB[2];

				this.cornerB[0] = tempX;
				this.cornerB[1] = tempY;
				this.cornerB[2] = tempZ;
			}
		}

		@Override
		public ConnectedRoad clone() {
			ConnectedRoad c = new ConnectedRoad(this.vx, this.vy, this.vz, 1);
			c.cornerA = this.cornerA.clone();
			c.cornerB = this.cornerB.clone();
			c.cornerAId = this.cornerAId;
			c.cornerBId = this.cornerBId;
			return c;
		}

		public double vx; // X-component of road direction
		public double vy; // Y-component of road direction
		public double vz; // Z-component of road direction
		public int totalNumLanes;

		public double[] cornerA = new double[3]; // 1st corner coordinate in relative coordinate from intersec center
		public double[] cornerB = new double[3]; // 2nd corner coordinate in relative coordinate from intersec center
		public int cornerAId = -1;
		public int cornerBId = -1;
	}

	/**
	 * connected road information.
	 * _connectedRoad[global intersection id that road connected] == ConnectedRoad object.
	 */
	private LinkedHashMap<Integer, ConnectedRoad> _connectedRoad = new LinkedHashMap<Integer, ConnectedRoad>();
	/**
	 * _cornerIdToIntsecId[local road corner id] == global intersection id that road connected
	 */
	private HashMap<Integer, Integer> _cornerIdToIntsecId = new HashMap<Integer, Integer>();

	public IntsecShape() {}

	public IntsecShape(IntsecShape intsecShape) {
		if(intsecShape==null) {
			return;
		}
		// deep copy from intsecShape to this
		for(Integer intsecId : intsecShape.keySet()) {
			ConnectedRoad road = intsecShape.getRoad(intsecId);
			if(road!=null) {
				_connectedRoad.put(intsecId, road.clone());
				_cornerIdToIntsecId.put(road.cornerAId, intsecId);
				_cornerIdToIntsecId.put(road.cornerBId, intsecId);
			}
		}
	}

	/**
	 *
	 * @param neighborIntsecId intersection ID of neighbor intersection
	 * @param vx X-component of road direction
	 * @param vy Y-component of road direction
	 * @param vz Z-component of road direction
	 * @param totalNumLanes total number of lanes that the road has
	 */
	public void add(int neighborIntsecId, double vx, double vy, double vz, int totalNumLanes) {
		ConnectedRoad road = new ConnectedRoad(vx, vy, vz, totalNumLanes);

		int numRoads = _connectedRoad.size();
		road.cornerAId = 2 * numRoads;
		road.cornerBId = 2 * numRoads + 1;

		_connectedRoad.put(neighborIntsecId, road);
		_cornerIdToIntsecId.put(road.cornerAId, neighborIntsecId);
		_cornerIdToIntsecId.put(road.cornerBId, neighborIntsecId);
	}

	/**
	 * Return normal 2D vector that is orthogonal to given 2D vector.
	 * The direction from given vector to the normal vector is Counter-clockwise.
	 * @param vx X-component of given vector
	 * @param vy Y-component of given vector
	 * @return normal 2D vector (x, y)
	 */
	private static double[] CalcOrthogonal(double vx, double vy) {
		double[] orthogonal = new double[2];

		if(Math.abs(vy) < Double.MIN_VALUE) {
			orthogonal[0] = 0;
			orthogonal[1] = 1;
		}else {
			orthogonal[0] = 1;
			orthogonal[1] = -vx / vy;
		}

		double cross = vx * orthogonal[1] - vy * orthogonal[0];
		if(cross < 0) {
			// invert orthogonal to become given vector->orthogonal to be Counter-clockwise
			orthogonal[0] = -orthogonal[0];
			orthogonal[1] = -orthogonal[1];
		}

		// normalize length
		double size = Math.sqrt(orthogonal[0] * orthogonal[0] + orthogonal[1] * orthogonal[1]);
		orthogonal[0] /= size;
		orthogonal[1] /= size;

		return orthogonal;
	}

	/**
	 * Initialize vertex coordinates.
	 */
	public void init() {
		ArrayList<Integer> neighborIntsecs = new ArrayList<Integer>();
		for(Integer intsecId : _connectedRoad.keySet()) {
			neighborIntsecs.add(intsecId);
		}

		final double SHAPE_MARGIN = 1.0;
		for(int i=0; i<neighborIntsecs.size(); i++) {
			int j = i+1;
			if(neighborIntsecs.size()<=j) {
				j=0;
			}

			int intsecId = neighborIntsecs.get(i);
			int intsecIdNext = neighborIntsecs.get(j);

			ConnectedRoad road = _connectedRoad.get(intsecId);
			ConnectedRoad roadNext = _connectedRoad.get(intsecIdNext);
			if(road==null || roadNext==null) {
				continue;
			}

			double harfOfRoadWidth = Road.LANE_WIDTH * road.totalNumLanes / 2.0 + Road.ROADSIDE_WIDTH + Road.WALK_WIDTH;
			double harfOfRoadWidthNext = Road.LANE_WIDTH * roadNext.totalNumLanes / 2.0 + Road.ROADSIDE_WIDTH + Road.WALK_WIDTH;

			double[] direction = { road.vx, road.vy };
			double[] directionNext = { roadNext.vx, roadNext.vy };

			// normalize length
			double size;
			size = Math.sqrt(direction[0] * direction[0] + direction[1] * direction[1]);
			direction[0] /= size;
			direction[1] /= size;
			size = Math.sqrt(directionNext[0] * directionNext[0] + directionNext[1] * directionNext[1]);
			directionNext[0] /= size;
			directionNext[1] /= size;

			double[] ortho = CalcOrthogonal(road.vx, road.vy);
			double[] orthoNext = CalcOrthogonal(roadNext.vx, roadNext.vy);

			// ** Find the intersection point of two lines. **
			// Here by
			// line 1 is (x, y) = harfOfRoadWidth * ortho + Coeff1 * direction;
			// line 2 is (x, y) = harfOfRoadWidthNext * orthoNext + Coeff2 * directionNext;
			// and at intersection point
			// harfOfRoadWidth * ortho + Coeff1 * direction == harfOfRoadWidthNext * orthoNext + Coeff2 * directionNext

			double denominator = direction[0]*directionNext[1] - direction[1]*directionNext[0];
			if(Math.abs(denominator) < Double.MIN_VALUE) {
				// line 1 and line 2 do not intersect (because the angle of 2 lines is 0 deg or 160 deg).
				// So not use intersection point but other base points,
				double[] basePoint1 = {
					harfOfRoadWidth * ortho[0],
					harfOfRoadWidth * ortho[1]
				};
				double[] basePoint2 = {
					harfOfRoadWidthNext * (-orthoNext[0]),
					harfOfRoadWidthNext * (-orthoNext[1])
				};
				// change vertex positions
				road.cornerB[0] = basePoint1[0] + SHAPE_MARGIN * direction[0];
				road.cornerB[1] = basePoint1[1] + SHAPE_MARGIN * direction[1];
				roadNext.cornerA[0] = basePoint2[0] + SHAPE_MARGIN * directionNext[0];
				roadNext.cornerA[1] = basePoint2[1] + SHAPE_MARGIN * directionNext[1];
			}else {
				double numerator1 = ortho[0]*directionNext[1] - ortho[1]*directionNext[0];
				double numerator2 = orthoNext[0]*directionNext[1] - orthoNext[1]*directionNext[0];
				double Coeff1 = (-harfOfRoadWidth * numerator1 - harfOfRoadWidthNext * numerator2) / denominator;
				double[] intersectionPoint = {
					harfOfRoadWidth * ortho[0] + Coeff1 * direction[0],
					harfOfRoadWidth * ortho[1] + Coeff1 * direction[1]
				};
				// change vertex positions
				road.cornerB[0] = intersectionPoint[0] + SHAPE_MARGIN * direction[0];
				road.cornerB[1] = intersectionPoint[1] + SHAPE_MARGIN * direction[1];
				roadNext.cornerA[0] = intersectionPoint[0] + SHAPE_MARGIN * directionNext[0];
				roadNext.cornerA[1] = intersectionPoint[1] + SHAPE_MARGIN * directionNext[1];
			}
		}
	}

	public Set<Integer> keySet() {
		return _connectedRoad.keySet();
	}

	private ConnectedRoad getRoad(int intsecId) {
		return _connectedRoad.get(intsecId);
	}

	public double[] getDirection(int intsecId) {
		ConnectedRoad road = _connectedRoad.get(intsecId);
		if (road == null) {
			return null;
		}

		double[] direction = { road.vx, road.vy, road.vz };
		return direction;
	}

	public double[][] getCorners(int intsecId) {
		ConnectedRoad road = _connectedRoad.get(intsecId);
		if (road == null) {
			return null;
		}

		double[][] corners = {
				{road.cornerA[0], road.cornerA[1], road.cornerA[2]},
				{road.cornerB[0], road.cornerB[1], road.cornerA[2]}
		};
		return corners;
	}

	public int getNumVertices() {
		return _connectedRoad.size() * 2;
	}
	/**
	 * returns corner 3D coordinate (x, y, z)
	 */
	public double[] getCorner(int cornerId) {
		Integer intsecId = _cornerIdToIntsecId.get(cornerId);
		if (intsecId == null) {
			return null;
		}

		ConnectedRoad road = _connectedRoad.get(intsecId);

		int cornerIndex = cornerId % 2;
		double[] corner = {0, 0, 0};
		if(cornerIndex == 0) {
			corner[0] = road.cornerA[0];
			corner[1] = road.cornerA[1];
			corner[2] = road.cornerA[2];
		}else if(cornerIndex == 1) {
			corner[0] = road.cornerB[0];
			corner[1] = road.cornerB[1];
			corner[2] = road.cornerB[2];
		}else {
			corner = null;
		}

		return corner;
	}

	/**
	 * returns corner 3D coordinate (x, y, z)
	 */
	public double[] getCorner(int intsecId, int cornerIndex) {
		ConnectedRoad road = _connectedRoad.get(intsecId);
		if (road == null) {
			return null;
		}

		double[] corner = {0, 0, 0};
		if(cornerIndex == 0) {
			corner[0] = road.cornerA[0];
			corner[1] = road.cornerA[1];
			corner[2] = road.cornerA[2];
		}else if(cornerIndex == 1) {
			corner[0] = road.cornerB[0];
			corner[1] = road.cornerB[1];
			corner[2] = road.cornerB[2];
		}else {
			corner = null;
		}

		return corner;
	}

	public int getCornerId(int intsecId, int cornerIndex) {
		ConnectedRoad road = _connectedRoad.get(intsecId);
		if (road == null) {
			return -1;
		}

		int cornerId = -1;
		if(cornerIndex == 0) {
			 cornerId = road.cornerAId;
		}else if(cornerIndex == 1) {
			cornerId = road.cornerBId;
		}
		return  cornerId;
	}

	public void setCorner(int cornerId, double x, double y, double z) {
		Integer intsecId = _cornerIdToIntsecId.get(cornerId);
		if (intsecId == null) {
			return;
		}

		ConnectedRoad road = _connectedRoad.get(intsecId);
		if (road == null) {
			return;
		}

		int cornerIndex = cornerId % 2;
		if(cornerIndex == 0) {
			road.cornerA[0] = x;
			road.cornerA[1] = y;
			road.cornerA[2] = z;
		}else if(cornerIndex == 1) {
			road.cornerB[0] = x;
			road.cornerB[1] = y;
			road.cornerB[2] = z;
		}
	}

	public void setCorner2D(int cornerId, double x, double y) {
		Integer intsecId = _cornerIdToIntsecId.get(cornerId);
		if (intsecId == null) {
			return;
		}

		ConnectedRoad road = _connectedRoad.get(intsecId);
		if (road == null) {
			return;
		}

		int cornerIndex = cornerId % 2;
		if(cornerIndex == 0) {
			road.cornerA[0] = x;
			road.cornerA[1] = y;
		}else if(cornerIndex == 1) {
			road.cornerB[0] = x;
			road.cornerB[1] = y;
		}
	}

	public void setCorner2D(int intsecId, int cornerIndex, double x, double y) {
		ConnectedRoad road = _connectedRoad.get(intsecId);
		if (road == null) {
			return;
		}

		if(cornerIndex == 0) {
			road.cornerA[0] = x;
			road.cornerA[1] = y;
		}else if(cornerIndex == 1) {
			road.cornerB[0] = x;
			road.cornerB[1] = y;
		}
	}

	public void translate(int intsecId, int cornerIndex, double xShift, double yShift) {
		ConnectedRoad road = _connectedRoad.get(intsecId);

		if(cornerIndex == 0) {
			road.cornerA[0] += xShift;
			road.cornerA[1] += yShift;
		}else if(cornerIndex == 1) {
			road.cornerB[0] += xShift;
			road.cornerB[1] += yShift;
		}
	}
}
