package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.BasicStroke;
import java.awt.Color;
import java.awt.Font;
import java.awt.FontMetrics;
import java.awt.Graphics;
import java.awt.Graphics2D;
import java.awt.LayoutManager;
import java.awt.Point;
import java.awt.Polygon;
import java.awt.Rectangle;
import java.awt.RenderingHints;
import java.awt.event.MouseEvent;
import java.awt.event.MouseListener;
import java.awt.event.MouseWheelEvent;
import java.awt.event.MouseWheelListener;
import java.awt.geom.AffineTransform;
import java.awt.geom.Ellipse2D;
import java.awt.geom.NoninvertibleTransformException;
import java.awt.geom.Point2D;

import javax.swing.JPanel;
import javax.swing.event.MouseInputListener;


public class IntsecShapeFrame extends JPanel implements MouseListener, MouseWheelListener, MouseInputListener {
	private IntsecShape _intsecShape = null;
	private double _displayRotation = 0.0;
	private double _displayScale = 1.0;
	private Point _displayTranslation = new Point(0, 0);
	private Point _displayVertexDifference = new Point(0, 0);
	private Point _dragPrevPosition = new Point(0, 0);
	private Point2D _vertexPositionAtSelected = null; // Vertex position at mouse selection . This position will not be updated in on mouse drag
	private Point2D _vertexPositionAtDragStart = null;
	private Point _hitTestPosition = null;
	private int _pressedMouseButton = MouseEvent.NOBUTTON;
	private boolean _setScaleToFit = true;

	private class SelectedVertex {
		public int intersecId = -1;
		public int cornerIndex = -1;
		public static final int CORNER_A = 0;
		public static final int CORNER_B = 1;

		public SelectedVertex(int intersecId, int cornerIndex) {
			this.intersecId = intersecId;
			this.cornerIndex = cornerIndex;
		}
	}
	private SelectedVertex _selectedVertex = null;
	private IntsecShapeDialog _parent = null;

	public IntsecShapeFrame(IntsecShapeDialog parent, LayoutManager layout) {
		super(layout);
		_parent = parent;
		setBackground(Color.GRAY);
		addMouseListener(this);
		addMouseMotionListener(this);
		addMouseWheelListener(this);
	}

	public void init(IntsecShape intsecShape) {
		_intsecShape = intsecShape;

		if(_selectedVertex != null) {
			double[] corner = _intsecShape.getCorner(_selectedVertex.intersecId, _selectedVertex.cornerIndex);
			int cornerId = _intsecShape.getCornerId(_selectedVertex.intersecId, _selectedVertex.cornerIndex);
			_parent.setStatus(String.format("vertex ID %d : (%f, %f, %f)", cornerId, corner[0], corner[1], corner[2]));
			_vertexPositionAtSelected = new Point2D.Double(corner[0], corner[1]);
		}
	}

	public IntsecShape getIntsecShape() {
		return _intsecShape;
	}

	public boolean zoomInOut(int numSteps) {
		final double CHNAGE_RATIO = 0.2;
		final double MAX_SCALE = 100.0;
		final double MIN_SCALE = 0.0001;

		if (numSteps > 0) {
			if (_displayScale >= MAX_SCALE) {
				return false;
			}
			for (int step = 0; step < numSteps; step++) {
				_displayScale += _displayScale * CHNAGE_RATIO;
			}
			if (_displayScale > MAX_SCALE) {
				_displayScale = MAX_SCALE;
			}
		} else if (numSteps < 0) {
			if (_displayScale <= MIN_SCALE) {
				return false;
			}
			numSteps = -numSteps;
			for (int step = 0; step < numSteps; step++) {
				_displayScale -= _displayScale * CHNAGE_RATIO;
			}
			if (_displayScale < MIN_SCALE) {
				_displayScale = MIN_SCALE;
			}
		} else {
			return false;
		}

		repaint();
		return true;
	}

	public int getSelectedCornerId() {
		if(_selectedVertex==null) {
			return -1;
		}
		return _intsecShape.getCornerId(_selectedVertex.intersecId, _selectedVertex.cornerIndex);
	}
	/**
	 * return vertex coordinate (x, y, z)
	 * @return (x, y, z). if specified vertex does not exist, return null.
	 */
	public double[] getVertexCoordinate(int cornerId) {
		double[] corner = _intsecShape.getCorner(cornerId);
		if(corner==null) {
			return null;
		}
		double[] ret = {corner[0], corner[1], corner[2]};
		return ret;
	}

	public void setVertexCoordinate(int cornerId, double x, double y, double z) {
		_intsecShape.setCorner2D(cornerId, x, y);
		_parent.setStatus(String.format("vertex ID %d : (%f, %f, %f)", cornerId, x, y, z));
		_vertexPositionAtSelected = new Point2D.Double(x, y);
	}

	public void fit() {
		_displayTranslation.setLocation(0.0, 0.0);
		_setScaleToFit = true;
		repaint();
	}

	@Override
	public void mouseDragged(MouseEvent e) {
		int x = e.getX();
		int y = e.getY();

		if(_selectedVertex == null) {
			if(_pressedMouseButton== MouseEvent.BUTTON1) {
				double xShift = _displayTranslation.getX() + (x - _dragPrevPosition.getX());
				double yShift = _displayTranslation.getY() + (y - _dragPrevPosition.getY());
				_displayTranslation.setLocation(xShift, yShift);
				_dragPrevPosition.setLocation(x, y);
			}else if(_pressedMouseButton== MouseEvent.BUTTON3) {
				_displayRotation += 360.0 * ((x - _dragPrevPosition.getX()) / getWidth());
				_dragPrevPosition.setLocation(x, y);
			}
		}else {
			double xDiff = x - _dragPrevPosition.getX();
			double yDiff = y - _dragPrevPosition.getY();
			_displayVertexDifference.setLocation(xDiff, yDiff);
			_dragPrevPosition.setLocation(x, y);
		}
		repaint();
	}

	@Override
	public void mouseMoved(MouseEvent e) {

	}

	@Override
	public void mouseWheelMoved(MouseWheelEvent e) {
		int numSteps = -e.getWheelRotation();
		zoomInOut(numSteps);
	}

	@Override
	public void mouseClicked(MouseEvent e) {

	}

	@Override
	public void mousePressed(MouseEvent e) {
		// For mouse drag
		_pressedMouseButton = e.getButton();
		_dragPrevPosition.setLocation(e.getX(), e.getY());

		// For hit test
		if(_hitTestPosition==null) {
			_hitTestPosition = new Point(0, 0);
		}
		_hitTestPosition.setLocation(e.getX(), e.getY());
		repaint();
	}

	@Override
	public void mouseReleased(MouseEvent e) {
		_pressedMouseButton = MouseEvent.NOBUTTON;

		if(_vertexPositionAtDragStart!=null) {
			if(_selectedVertex!=null) {
				// Record operation to undo/redo vertex drag
				int intsecId = _selectedVertex.intersecId;
				int cornerIndex = _selectedVertex.cornerIndex;
				double[] corner = _intsecShape.getCorner(intsecId, cornerIndex);
				int cornerId = _intsecShape.getCornerId(intsecId, cornerIndex);

				SubOperationManager operationManager = _parent.getOperationManager();
				operationManager.startOperation("Intersection.DragVertex");
				class DragVertexTask implements Task {
					protected IntsecShapeFrame intsecShapeFrame;
					protected int cornerId;
					protected double oldX;
					protected double oldY;
					protected double oldZ;
					protected double newX;
					protected double newY;
					protected double newZ;
					DragVertexTask (IntsecShapeFrame intsecShapeFrame, int cornerId, double oldX, double oldY, double oldZ, double newX, double newY, double newZ) {
						this.intsecShapeFrame = intsecShapeFrame;
						this.cornerId = cornerId;
						this.oldX = oldX;
						this.oldY = oldY;
						this.oldZ = oldZ;
						this.newX = newX;
						this.newY = newY;
						this.newZ = newZ;
					}
					@Override
					public void redo() {
						this.intsecShapeFrame.setVertexCoordinate(this.cornerId, this.newX, this.newY, this.newZ);
						this.intsecShapeFrame.repaint();
					}
					@Override
					public void undo() {
						//System.out.println("undo: " + this.oldX + "," + this.oldY + "," + this.oldZ)
						this.intsecShapeFrame.setVertexCoordinate(this.cornerId, this.oldX, this.oldY, this.oldZ);
						this.intsecShapeFrame.repaint();
					}
				}
				Task dragVertexTask = new DragVertexTask(
					this,
					cornerId,
					_vertexPositionAtDragStart.getX(), _vertexPositionAtDragStart.getY(), corner[2],
					corner[0], corner[1], corner[2]);
				dragVertexTask.redo();
				operationManager.addTask(dragVertexTask);
				operationManager.finishOperation();
			}
			_vertexPositionAtDragStart = null;
		}
	}

	@Override
	public void mouseEntered(MouseEvent e) {

	}

	@Override
	public void mouseExited(MouseEvent e) {

	}

	/**
	 * Paint event handling
	 */
	@Override
	public void paintComponent(Graphics g) {
		super.paintComponent(g);

		if(_intsecShape==null) {
			return;
		}

		Graphics2D g2d = (Graphics2D) g;
		g2d.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
		AffineTransform prevTransform = g2d.getTransform();

		int harfOfWidth = getWidth() / 2;
		int harfOfHeight = getHeight() / 2;
		g2d.translate(harfOfWidth, harfOfHeight); // set origin to panel center

		double dx = _displayTranslation.getX();
		double dy = _displayTranslation.getY();
		g2d.translate(dx, dy);

		g2d.scale(1.0, -1.0); // flip y-axis
		g2d.scale(_displayScale, _displayScale);

		g2d.rotate(Math.toRadians(_displayRotation));

		double scale = 30.0; // if this scale dose not exists (i.e. scale == 1.0), vertex drag operation will not moved smoothly in usulal size of intersection.
		int originalMarkerRadius = 10;
		float originalLineWidth = 1.0f;
		int markerRadius = (int) Math.max(originalMarkerRadius / _displayScale, 1.0);
		float lineWidth = (float)Math.max(originalLineWidth / _displayScale, 0.5);

		if(_setScaleToFit) {
			// adjust scale to display all roads
			_displayScale *= (calcExtraDisplayScaleToFit(g2d) / scale);
			_setScaleToFit = false;
		}

		g2d.setStroke(new BasicStroke(lineWidth));

		// Move selected vertex if user operation exist
		if(_displayVertexDifference.getX()!=0.0 || _displayVertexDifference.getY()!=0.0) {
			if(_selectedVertex!=null) {
				AffineTransform transformForDisplay = g2d.getTransform();
				Point2D pointDisplayOrigin =  new Point2D.Double(0, 0);
				Point2D pointPhysicalOrigin = new Point2D.Double(0, 0);
				Point2D pointDisplay = new Point2D.Double(_displayVertexDifference.getX(), _displayVertexDifference.getY());
				Point2D pointPhysical = new Point2D.Double(0, 0);
				try {
					transformForDisplay.inverseTransform(pointDisplayOrigin, pointPhysicalOrigin);
					transformForDisplay.inverseTransform(pointDisplay, pointPhysical);
				} catch (NoninvertibleTransformException e) {
					pointPhysical = null;
				}
				if(pointPhysical != null) {
					int intsecId = _selectedVertex.intersecId;
					int cornerIndex = _selectedVertex.cornerIndex;
					double xDiff = (pointPhysical.getX()-pointPhysicalOrigin.getX()) / scale;
					double yDiff = (pointPhysical.getY()-pointPhysicalOrigin.getY()) / scale;
					_intsecShape.translate(intsecId, cornerIndex, xDiff, yDiff);

					double[] corner = _intsecShape.getCorner(intsecId, cornerIndex);
					int cornerId = _intsecShape.getCornerId(intsecId, cornerIndex);
					_parent.setStatus(
							String.format("vertex ID %d : (%f, %f, %f) → (%f, %f, %f)",
							cornerId,
							_vertexPositionAtSelected.getX(), _vertexPositionAtSelected.getY(), corner[2],
							corner[0], corner[1], corner[2]));

					if(_vertexPositionAtDragStart==null) {
						_vertexPositionAtDragStart = new Point2D.Double(_vertexPositionAtSelected.getX(), _vertexPositionAtSelected.getY());
					}
				}
			}
			_displayVertexDifference.setLocation(0, 0);
		}

		// Hit test with mouse click coordinate
		if(_hitTestPosition!=null) {
			AffineTransform transformForDisplay = g2d.getTransform();

			// convert display coordinate to physical coordinate
			Point2D pointDisplay = new Point2D.Double(_hitTestPosition.getX(), _hitTestPosition.getY());
			Point2D pointPhysical = new Point2D.Double(0, 0);
			try {
				transformForDisplay.inverseTransform(pointDisplay, pointPhysical);
			} catch (NoninvertibleTransformException e) {
				pointPhysical = null;
			}

			if(pointPhysical != null) {
				// If matrix is not Identity matrix, hit test must be failed.
				g2d.setTransform(new AffineTransform());

				final int HIT_RANGE = 5;
				Rectangle hitRect = new Rectangle((int)pointPhysical.getX() - HIT_RANGE/2, (int)pointPhysical.getY() - HIT_RANGE/2, HIT_RANGE, HIT_RANGE);

				//ArrayList<Ellipse2D> circles = new ArrayList<Ellipse2D>();
				for(int intsecId : _intsecShape.keySet()) {
					double[][] corners = _intsecShape.getCorners(intsecId);
					int[] pointA = {(int)(corners[0][0]*scale), (int)(corners[0][1]*scale)};
					int[] pointB = {(int)(corners[1][0]*scale), (int)(corners[1][1]*scale)};

					Ellipse2D cirleA = new Ellipse2D.Double(pointA[0] - markerRadius, pointA[1] - markerRadius, markerRadius*2, markerRadius*2);
					Ellipse2D cirleB = new Ellipse2D.Double(pointB[0] - markerRadius, pointB[1] - markerRadius, markerRadius*2, markerRadius*2);
					//circles.add(cirleA);
					//circles.add(cirleB);

					if(g2d.hit(hitRect, cirleA, false)) {
						int cornerId = _intsecShape.getCornerId(intsecId, SelectedVertex.CORNER_A);
						_selectedVertex = new SelectedVertex(intsecId, SelectedVertex.CORNER_A);
						_vertexPositionAtSelected = new Point2D.Double(corners[0][0], corners[0][1]);
						_parent.setStatus(String.format("vertex ID %d : (%f, %f, %f)", cornerId, corners[0][0], corners[0][1], corners[0][2]));
						break;
					}else if(g2d.hit(hitRect, cirleB, false)) {
						int cornerId = _intsecShape.getCornerId(intsecId, SelectedVertex.CORNER_B);
						_selectedVertex = new SelectedVertex(intsecId, SelectedVertex.CORNER_B);
						_vertexPositionAtSelected = new Point2D.Double(corners[1][0], corners[1][1]);
						_parent.setStatus(String.format("vertex ID %d : (%f, %f, %f)", cornerId, corners[1][0], corners[1][1], corners[1][2]));
						break;
					}else {
						_selectedVertex = null;
						_vertexPositionAtSelected = null;
						_parent.setStatus("");
					}
				}

				// Draw to check shapes
				//g2d.setTransform(transformForDisplay);
				//g2d.setColor(Color.GREEN);
				//for(Ellipse2D c : circles) {
				//	g2d.fill(c);
				//}
				//g2d.setColor(Color.RED);
				//g2d.fill(hitRect);
			}

			g2d.setTransform(transformForDisplay);
			_hitTestPosition = null;
		}


		// Draw shapes
		int numVertices = _intsecShape.getNumVertices();
		if(0 < numVertices) {
			double[] startPoint = _intsecShape.getCorner(0);
			double[] point = startPoint.clone();
			for(int cornerId=1; cornerId<numVertices; cornerId++) {
				double[] endPoint = _intsecShape.getCorner(cornerId);
				drawLine(g2d, (int)(point[0]*scale), (int)(point[1]*scale), (int)(endPoint[0]*scale), (int)(endPoint[1]*scale));
				point[0] = endPoint[0];
				point[1] = endPoint[1];
			}
			drawLine(g2d, (int)(point[0]*scale), (int)(point[1]*scale), (int)(startPoint[0]*scale), (int)(startPoint[1]*scale));
		}
		for(int intsecId : _intsecShape.keySet()) {
			double[] roadDirection = _intsecShape.getDirection(intsecId);
			double[][] corners = _intsecShape.getCorners(intsecId);
			int[] direction = {(int)roadDirection[0], (int)roadDirection[1]};
			int[] pointA = {(int)(corners[0][0]*scale), (int)(corners[0][1]*scale)};
			int[] pointB = {(int)(corners[1][0]*scale), (int)(corners[1][1]*scale)};

			drawRoad(g2d, pointA, pointB, direction, intsecId);

			if(_selectedVertex!=null && _selectedVertex.intersecId==intsecId) {
				if(_selectedVertex.cornerIndex==SelectedVertex.CORNER_A) {
					drawSelectedCircle(g2d, pointA[0], pointA[1], markerRadius);
					drawCircle(g2d, pointB[0], pointB[1], markerRadius);
				}else{ // _selectedVertex.cornerIndex==SelectedVertex.CORNER_B
					drawCircle(g2d, pointA[0], pointA[1], markerRadius);
					drawSelectedCircle(g2d, pointB[0], pointB[1], markerRadius);
				}
			}else {
				drawCircle(g2d, pointA[0], pointA[1], markerRadius);
				drawCircle(g2d, pointB[0], pointB[1], markerRadius);
			}
		}

		// Draw base point
		g2d.scale(1/_displayScale, 1/_displayScale);
		g2d.setStroke(new BasicStroke(originalLineWidth));
		drawBasePoint(g2d, 0, 0, originalMarkerRadius);

		g2d.setTransform(prevTransform);
	}

	private double calcExtraDisplayScaleToFit(Graphics2D g2d) {
		// display range radius
		double maxRadius = 0.0;
		int numVertices = _intsecShape.getNumVertices();
		for(int i=0; i<numVertices; i++) {
			double[] coord = _intsecShape.getCorner(i);
			double r2 = coord[0] * coord[0] + coord[1] * coord[1];
			if(maxRadius < r2) {
				maxRadius = r2;
			}
		}
		maxRadius = Math.sqrt(maxRadius);
		maxRadius *= 2.0;

		// calculation extra scale
		Point2D pointDisplay =  new Point2D.Double(0, 0);
		Point2D pointPhysical = new Point2D.Double(0, 0);
		AffineTransform t = g2d.getTransform();
		try {
			t.inverseTransform(pointDisplay, pointPhysical);
		} catch (NoninvertibleTransformException e) {
			pointPhysical = null;
		}
		double extraScale = -1.0;
		if(pointPhysical!=null) {
			extraScale = Math.abs(pointPhysical.getY() / maxRadius);
		}
		return extraScale;
	}

	private void drawBasePoint(Graphics2D g2d, int x, int y, int radius) {
		int diff = (int) (radius / Math.sqrt(2.0));
		drawCircle(g2d, x, y, radius);
		drawLine(g2d, x-diff, y-diff, x+diff, y+diff);
		drawLine(g2d, x-diff, y+diff, x+diff, y-diff);
	}

	private void drawRoad(Graphics2D g2d, int[] cornerA, int[] cornerB, int[] direction, int intsecId) {
		int[] vec = {
				cornerB[0] - cornerA[0],
				cornerB[1] - cornerA[1]
		};

		double length = Math.sqrt(vec[0] * vec[0] + vec[1] * vec[1]);
		if(length <= 0) {
			return;
		}

		// Claculation normalized direction
		double size = Math.sqrt(direction[0] * direction[0] + direction[1] * direction[1]);
		double[] normalizedDirection = {
				direction[0] / size,
				direction[1] / size,
		};

		AffineTransform prevTransform = g2d.getTransform();
		g2d.setTransform(new AffineTransform(prevTransform));

		// Draw road with polygon
		Polygon polygon = new Polygon ();
		polygon.addPoint(cornerA[0], cornerA[1]);
		polygon.addPoint(cornerB[0], cornerB[1]);
		polygon.addPoint(cornerB[0] + (int)(length*normalizedDirection[0]), cornerB[1]+ (int)(length*normalizedDirection[1]));
		polygon.addPoint(cornerA[0] + (int)(length*normalizedDirection[0]), cornerA[1]+ (int)(length*normalizedDirection[1]));
		g2d.setColor(Color.WHITE);
		g2d.fillPolygon(polygon);
		g2d.setColor(Color.BLACK);
		g2d.drawPolygon(polygon);

		// Setup font
		int defaultFontSize = 12;
		String str = "Intersection " + intsecId;
		Font font = new Font("Arial", Font.PLAIN, defaultFontSize);
		FontMetrics fm = g2d.getFontMetrics(font);
		int width = fm.stringWidth(str);

		// Adjust font size
		int fontSize = (int) (defaultFontSize * (length * 0.6) / width);
		font = new Font("Arial", Font.PLAIN, fontSize);
		g2d.setFont(font);
		fm = g2d.getFontMetrics(font);
		width = fm.stringWidth(str);
		int height = fm.getHeight();

		// Draw string
		AffineTransform prevTransform2 = g2d.getTransform();
		g2d.setTransform(new AffineTransform(prevTransform2));
		g2d.scale(1, -1); // restor y-axis direction for text direction

		int xCenterOfRoad = (int)(cornerA[0] + (vec[0] + length * normalizedDirection[0]) / 2.0);
		int yCenterOfRoad = - (int)(cornerA[1] + (vec[1] + length * normalizedDirection[1]) / 2.0);
		double theta;
		if(0 < normalizedDirection[1]) {
			theta =  90.0 - Math.toDegrees(Math.acos(normalizedDirection[0]));
		} else {
			theta =  90.0 + Math.toDegrees(Math.acos(normalizedDirection[0]));
		}
		g2d.rotate(Math.toRadians(theta), xCenterOfRoad, yCenterOfRoad);

		int x = xCenterOfRoad - width/2;
		int y = yCenterOfRoad + height/2;
		g2d.drawString("↑", x + width/2, y - height);
		g2d.drawString(str, x, y);
		g2d.setTransform(prevTransform2);

		g2d.setTransform(prevTransform);
	}
	/*
	private void drawRoad(Graphics2D g2d, int[] cornerA, int[] cornerB, int[] direction, int intsecId) {
		int[] vec = {
				cornerB[0] - cornerA[0],
				cornerB[1] - cornerA[1]
		};

		double length = Math.sqrt(vec[0] * vec[0] + vec[1] * vec[1]);
		if(length <= 0) {
			return;
		}

		int cross = direction[0] * vec[1] - direction[1] * vec[0];
		double theta =  Math.toDegrees(Math.acos(vec[0] / length));
		if(cornerB[1] < cornerA[1]){
			if(0 < cross) {
				theta = 270 - theta;
			}else {
				theta = -theta;
			}
		}else{
			if(0 < cross) {
				theta = theta - 90;
			}else {
				theta = - (360 - theta);
			}
		}

		// Draw road as rectangle
		AffineTransform prevTransform = g2d.getTransform();
		g2d.setTransform(new AffineTransform(prevTransform));
		g2d.rotate(Math.toRadians(theta), cornerA[0], cornerA[1]);

		g2d.setColor(Color.WHITE);
		g2d.fillRect(cornerA[0], cornerA[1], (int)length, (int)length);

		g2d.setColor(Color.BLACK);
		g2d.drawRect(cornerA[0], cornerA[1], (int)length, (int)length);

		// Setup font
		int defaultFontSize = 12;
		String str = "Intersection " + intsecId;
		Font font = new Font("Arial", Font.PLAIN, defaultFontSize);
		FontMetrics fm = g2d.getFontMetrics(font);
		int width = fm.stringWidth(str);

		// Adjust font size
		int fontSize = (int) (defaultFontSize * (length * 0.6) / width);
		font = new Font("Arial", Font.PLAIN, fontSize);
		g2d.setFont(font);
		fm = g2d.getFontMetrics(font);
		width = fm.stringWidth(str);
		int height = fm.getHeight();

		// Draw string
		AffineTransform prevTransform2 = g2d.getTransform();
		g2d.setTransform(new AffineTransform(prevTransform2));
		g2d.scale(1, -1); // restor y-axis direction for text direction
		int xCenterOfRect = cornerA[0] + (int)(length/2);
		int yCenterOfRect = - (cornerA[1] + (int)(length/2));
		if(0 < cross) {
			g2d.rotate(Math.toRadians(90), xCenterOfRect, yCenterOfRect);
		}
		int x = xCenterOfRect - width/2;
		int y = yCenterOfRect + height/2;
		g2d.drawString("↑", x + width/2, y - height);
		g2d.drawString(str, x, y);
		g2d.setTransform(prevTransform2);

		g2d.setTransform(prevTransform);
	}
	*/

	private void drawLine(Graphics2D g2d, int x1, int y1, int x2, int y2) {
		g2d.setColor(Color.BLACK);
		g2d.drawLine(x1, y1, x2, y2);
	}

	private void drawSelectedCircle(Graphics2D g2d, int centerX, int centerY, int radius) {
		drawCircle(g2d, centerX, centerY, radius, new Color(29, 154, 120), new Color(18, 112, 86));
	}

	private void drawCircle(Graphics2D g2d, int centerX, int centerY, int radius) {
		drawCircle(g2d, centerX, centerY, radius, Color.WHITE, Color.BLACK);
	}

	private void drawCircle(Graphics2D g2d, int centerX, int centerY, int radius, Color fillColor, Color borderColor) {
		int x = centerX-radius;
		int y = centerY-radius;
		int width = radius*2;
		int height = radius*2;
		g2d.setColor(fillColor);
		g2d.fillOval(x, y, width, height);
		g2d.setColor(borderColor);
		g2d.drawOval(x, y, width, height);
	}

	public static void main(String[] args) {
		Intsec intsec1 = new Intsec(0);
		intsec1.setMapPos(50, 50, 0);

		Intsec intsec2 = new Intsec(2);
		intsec2.setMapPos(100, 100, 0);

		Road road1 = new Road(0, intsec1, intsec2);
		intsec1.addRoad(intsec2.getIntsecId(), road1);
		intsec2.addRoad(intsec1.getIntsecId(), road1);

		IntsecShapeDialog dialog = new IntsecShapeDialog(null);
		dialog.init(intsec1.makeIntsecShape(), intsec1.getIntsecId());

		dialog.setVisible(true);
	}
}
