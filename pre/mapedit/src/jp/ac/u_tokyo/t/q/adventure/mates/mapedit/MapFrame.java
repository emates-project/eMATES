package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.BasicStroke;
import java.awt.Color;
import java.awt.Cursor;
import java.awt.Dimension;
import java.awt.Graphics;
import java.awt.Graphics2D;
import java.awt.Point;
import java.awt.Rectangle;
import java.awt.Toolkit;
import java.awt.datatransfer.DataFlavor;
import java.awt.dnd.DnDConstants;
import java.awt.dnd.DropTarget;
import java.awt.dnd.DropTargetDragEvent;
import java.awt.dnd.DropTargetDropEvent;
import java.awt.dnd.DropTargetEvent;
import java.awt.dnd.DropTargetListener;
import java.awt.event.ComponentEvent;
import java.awt.event.ComponentListener;
import java.awt.event.MouseEvent;
import java.awt.event.MouseListener;
import java.awt.event.MouseMotionListener;
import java.awt.event.MouseWheelEvent;
import java.awt.event.MouseWheelListener;
import java.awt.geom.Rectangle2D;
import java.awt.image.BufferedImage;
import java.io.File;
import java.io.IOException;
import java.util.Iterator;
import java.util.logging.Logger;

import javax.imageio.ImageIO;
import javax.swing.ImageIcon;
import javax.swing.JLabel;
import javax.swing.JOptionPane;
import javax.swing.JPanel;
import javax.swing.JPopupMenu;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.filter.BulkRemoveFilter;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.filter.RectangluarAreaSearcher;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.filter.Searcher;

@SuppressWarnings("serial")
public class MapFrame extends JPanel implements MouseListener, MouseWheelListener, MouseMotionListener,
    ComponentListener, DropTargetListener, OperationEventListener {
  private static Logger _logger = Logger.getLogger(MapFrame.class.getName());
  public static final String TITLE = "MapEditor"; // Dialog title
  public static final int DRAGBEGIN_DIST = (Intsec.INTSEC_LABELSIZE / 4); // Distance
  // for
  // drag
  // beginning
  public static final int DRAGBEGIN_TIME = 300; // Time till drag beginning
  // (milliseconds)
  public static final String ITEM_MINETYPE = "application/x-dnditemdata"; // Item
  // data
  // type
  // for
  // drag
  public static final int ROADSELECT_MIN = (Intsec.INTSEC_LABELSIZE / 2); // Minimum
  // distance
  // for
  // road
  // selection
  public static final int DIALOG_NOPOS = 0x7FFFFFFF; // No dialog position
  // data
  public static final int MINIMUM_SIZE_X = 200; // Minimum width
  public static final int MINIMUM_SIZE_Y = 100; // Minimum height
  public static final double VIEWMAGNI_CHANGE = 0.2; // Increment value for
  // view magnification
  
  BufferedImage _backPixmap; // Back ground image (file)
  BufferedImage _dragWholePixmap; // Dragged whole image (except dragged line)
  int _intsecIdSelect; // Intersection ID of selected road
  int _intsecIdDest; // The other Intersection ID of selected road
  int _roadIdSelect; // Selected road ID
  
  private enum DragButton {
    none, button1, button3
  };
  
  private DragButton _clickDragButton; // Click and drag flag
  int _clickDragX, _clickDragY; // Position of click and drag
  
  enum DragType {
    none, intsec, road, roadRepl, scroll, range
  };
  
  DragType _dragType; // Dragging type
  int _intsecIdDrag; // Dragged intersection ID
  int _offsetDragX, _offsetDragY; // Offset for Dragging
  double _scrollBeginMapX, _scrollBeginMapY; // Map position of scroll
  // beginning
  int _dragRoadX, _dragRoadY; // Dragged road position in display system. This
  // values also be used in dragging intersection.
  int _dragRoadConX, _dragRoadConY; // Dragged road connected position in
  // display system.
  int _intsecIdReplCon; // Intersection ID that is connected to in road
  // replacing operation.
  int _intsecDialogX, _intsecDialogY, _roadDialogX, _roadDialogY; // Display
  // position
  // of data
  // editing
  // dialog
  /**
   * The select-rectangle during drag operation.
   * This rectangle is defined in View-scale, not in Map-scale.
   */
  private Rectangle _rangeSelectingRect = new Rectangle();
  /**
   * The select-rectangle at drag operation exiting.
   * This rectangle is defined in View-scale, not in Map-scale.
   */
  private Rectangle _rangeSelectedRect = null;
  private JPopupMenu _backupPopupMenu = null;
  
  boolean _dargging; // Whether dragged or not
  JLabel _dragedLabel; // Image label that displayed in dragging
  
  private enum DrawLineType {
    normal, selected, selectedDark
  };
  
  public MapFrame() {
    // Initializing
    _intsecIdSelect = _intsecIdDest = _roadIdSelect = _intsecIdDrag = _intsecIdReplCon = Map.MAP_NOID;
    _clickDragButton = DragButton.none;
    _clickDragX = _clickDragY = 0;
    _dragType = DragType.none;
    _offsetDragX = _offsetDragY = 0;
    _dragRoadX = _dragRoadY = _dragRoadConX = _dragRoadConY = 0;
    _intsecDialogX = _intsecDialogY = _roadDialogX = _roadDialogY = DIALOG_NOPOS;
    _scrollBeginMapX = _scrollBeginMapY = 0;
    _dargging = false;
    
    // Frame setting
    setMinimumSize(new Dimension(MINIMUM_SIZE_X, MINIMUM_SIZE_Y));
    addMouseListener(this);
    addMouseWheelListener(this);
    addMouseMotionListener(this);
    addComponentListener(this);
    new DropTarget(this, this);
    
    OperationManager operationManager = OperationManager.getInstance();
    operationManager.addOperationEventListener(this);
    
    // Sets null, because we want to add label at absolute coordinate.
    setLayout(null);
  }
  
  /**
   * Gets X coordinate of display position from map position. The value will
   * be rounded.
   *
   * @param mapX
   * @return
   */
  public int getViewX(double mapX) {
    // qDebug("MapFrame::getViewX %d->(-%f *%f)->%d", mapX,
    // app.getViewMapX(), app.getViewMagni(),
    // (int)(((double)mapX - app.getViewMapX()) * app.getViewMagni()));
    return (int) ((mapX - MapEdit.app.getViewMapX()) * MapEdit.app.getViewMagni() + 0.5);
  }
  
  /**
   * Gets Y coordinate of display position from map position. The value will
   * be rounded.
   *
   * @param mapY
   * @return
   */
  public int getViewY(double mapY) {
    // qDebug("MapFrame::getViewY %d->(-%f *%f)->%d", mapY,
    // app.getViewMapY(), app.getViewMagni(),
    // (int)(((double)mapY - app.getViewMapY()) * app.getViewMagni()));
    return (getHeight() - (int) ((mapY - MapEdit.app.getViewMapY()) * MapEdit.app.getViewMagni() + 0.5));
  }
  
  /**
   * Gets X coordinate of map position from display position. The value will
   * be rounded.
   *
   * @param viewX
   * @return
   */
  public double getMapX(int viewX) {
    return (viewX / MapEdit.app.getViewMagni() + MapEdit.app.getViewMapX() + 0.5);
  }
  
  /**
   * Gets Y coordinate of map position from display position. The value will
   * be rounded.
   *
   * @param viewY
   * @return
   */
  public double getMapY(int viewY) {
    // qDebug("MapFrame::getMapY %d->(-%f *%f)->%d", viewY,
    // app.getViewMapY(), app.getViewMagni(),
    // (int)((double)(height() - viewY) / app.getViewMagni() +
    // app.getViewMapY()));
    return ((getHeight() - viewY) / MapEdit.app.getViewMagni() + MapEdit.app.getViewMapY() + 0.5);
  }
  
  /**
   * Gets selected intsec ID.
   * @return
   */
  public int getIntsecIdSelect() {
    return _intsecIdSelect;
  }
  
  /**
   * Gets selected road ID.
   * @return
   */
  public int getRoadIdSelect() {
    return _roadIdSelect;
  }
  
  /**
   * Gets a rectangle in map scale from a rectangle in view scale.
   * @param rect Rectangle in View scale
   * @return Rectangle in Map scale
   */
  private Rectangle2D.Double getRectangleInMap(Rectangle rect) {
    double x = getMapX(rect.x);
    double y = getMapY(rect.y);
    double width = getMapX(rect.x + rect.width) - x;
    double height = getMapY(rect.y + rect.height) - y;
    
    return new Rectangle2D.Double(x, y, width, height);
  }
  
  /**
   * Changes edit mode
   */
  public void changeEditMode() {
    // Deselect
    if (MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.intsec)
      changeShowSelect(_intsecIdSelect, Map.MAP_NOID, Map.MAP_NOID);
  }
  
  /**
   * Gets intersection at specified coordinate. If there is no intersection
   * returns null.
   *
   * @param viewX
   * @param viewY
   * @return
   */
  private Intsec getIntsecAt(int viewX, int viewY) {
    RefObject<Iterator<Integer>> imi = new RefObject<Iterator<Integer>>(null);
    Intsec pIntsec;
    Map pMap = MapEdit.app.getMap();
    int intsecViewX, intsecViewY;
    
    pIntsec = pMap.nextIntsec(imi, true);
    while (pIntsec != null) {
      intsecViewX = getViewX(pIntsec.getMapPosX());
      intsecViewY = getViewY(pIntsec.getMapPosY());
      // qDebug("MapFrame::getIntsecAt intsec=(%d, %d) view=(%d, %d)",
      // intsecViewX, intsecViewY, viewX, viewY);
      if (intsecViewX - Intsec.INTSEC_LABELSIZE_H <= viewX && intsecViewY - Intsec.INTSEC_LABELSIZE_H <= viewY
          && intsecViewX + Intsec.INTSEC_LABELSIZE_H >= viewX && intsecViewY + Intsec.INTSEC_LABELSIZE_H >= viewY)
        return pIntsec;
      pIntsec = pMap.nextIntsec(imi);
    }
    return null;
  }
  
  /**
   * Gets road at specified coordinate. If there is no intersection returns
   * null.
   *
   * @param viewX
   * @param viewY
   * @return
   */
  private Road getRoadAt(int viewX, int viewY) {
    Map pMap = MapEdit.app.getMap();
    Road pRoad;
    Road pRoadSelect;
    RefObject<Iterator<Integer>> rmi = new RefObject<Iterator<Integer>>(null);
    double distancePrev;
    RefObject<Double> distance = new RefObject<Double>(0.0);
    
    pRoad = pMap.nextRoad(rmi, true);
    pRoadSelect = null;
    distancePrev = ROADSELECT_MIN;
    while (pRoad != null) {
      if (MapEdit.app.measureLinePoint(getViewX(pRoad.getIntsec(Road.ROAD_IT_SMALL).getMapPosX()),
          getViewY(pRoad.getIntsec(Road.ROAD_IT_SMALL).getMapPosY()),
          getViewX(pRoad.getIntsec(Road.ROAD_IT_LARGE).getMapPosX()),
          getViewY(pRoad.getIntsec(Road.ROAD_IT_LARGE).getMapPosY()), viewX, viewY, ROADSELECT_MIN, distance)) {
        if (distance.value.doubleValue() < distancePrev) {
          // qDebug("MapFrame::mouseReleaseEvent road %f-%f",
          // distance, distancePrev);
          pRoadSelect = pRoad;
          distancePrev = distance.value.doubleValue();
        }
      }
      pRoad = pMap.nextRoad(rmi);
    }
    return pRoadSelect;
  }
  
  // Operations-------------------------------------------------------
  
  /**
   * Mouse move event handling
   *
   * @param viewX
   * @param viewY
   */
  public void mouseMove(int viewX, int viewY) {
    // If mouse is clicked/dragged in a constant distance for a constant
    // time, starts drug.
    // qDebug("MapFrame::MouseMove");
    
    if (_clickDragButton == DragButton.none || _clickDragButton == DragButton.button3) {
      return;
    }
    
    // qDebug("MapFrame::MouseMove click-drag (%d,%d)", viewX, viewY);
    if (!_dargging
        || (Math.abs(_clickDragX - viewX) <= DRAGBEGIN_DIST && Math.abs(_clickDragY - viewY) <= DRAGBEGIN_DIST)) {
      return;
    }
    
    drag();
  }
  
  @Override
  public void mouseClicked(MouseEvent arg0) {
    // Do Nothing
  }
  
  @Override
  public void mouseEntered(MouseEvent arg0) {
    // Do Nothing
  }
  
  @Override
  public void mouseExited(MouseEvent arg0) {
    // Do Nothing
  }
  
  /**
   * Mouse press event handling
   */
  @Override
  public void mousePressed(MouseEvent event) {
    int button = event.getButton();
    if (button == MouseEvent.BUTTON1 || button == MouseEvent.BUTTON3) {
      _clickDragButton = (button == MouseEvent.BUTTON1) ? DragButton.button1 : DragButton.button3;
      _clickDragX = event.getX();
      _clickDragY = event.getY();
    }
  }
  
  /**
   * Mouse release event handling
   */
  @Override
  public void mouseReleased(MouseEvent event) {
    Map pMap = MapEdit.app.getMap();
    Intsec pIntsec;
    Road pRoad;
    boolean roadSelected;
    int intsecIdSmall, intsecIdLarge, intsecIdNew;
    double x, y;
    
    if (event.getButton() == MouseEvent.BUTTON1 && _dargging) {
      drop(event);
      exitDrag();
    }
    
    if (event.getButton() == MouseEvent.BUTTON3 && _dargging) {
      // Recovery popupmenu
      setComponentPopupMenu(_backupPopupMenu);
      _backupPopupMenu = null;
      exitDrag();
    }
    
    // If event source is mouse right button, click/drag. This check may not
    // be necessary.
    // qDebug("MapFrame::mouseReleaseEvent");
    // if (event.getButton() != MouseEvent.BUTTON1 || event.getButton() != MouseEvent.BUTTON3
    //     || _clickDragButton == DragButton.none) {
    //   return;
    // }
    if (event.getButton() != MouseEvent.BUTTON1 || _clickDragButton == DragButton.none) {
      return;
    }
    // qDebug("MapFrame::mouseReleaseEvent click");
    
    _clickDragButton = DragButton.none;
    
    // In case that an intersection was selected
    pIntsec = getIntsecAt(_clickDragX, _clickDragY);
    if (pIntsec != null) {
      changeShowSelect(pIntsec.getIntsecId(), Map.MAP_NOID, Map.MAP_NOID);
      showStatus(event.getX(), event.getY(), pIntsec.getIntsecId());
      
      // If edit mode is intersection-mode, Shows intersection editing
      // dialog.
      if (MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.intsec) {
        IntsecDialog id = new IntsecDialog(null);
        // qDebug("MapFrame::mouseReleaseEvent intsec dialog (%d, %d)",
        // _intsecDialogX, _intsecDialogY);
        id.init(pIntsec);
        if (_intsecDialogX != DIALOG_NOPOS) id.setLocation(_intsecDialogX, _intsecDialogY);
        
        if (id.exec() == Dialog.DialogCode.Accepted) {
          if (id.isDelete()) {
            OperationManager.getInstance().startOperation("Intersection.Delete");
            pMap.deleteIntsec(pIntsec.getIntsecId());
            OperationManager.getInstance().finishOperation();
            changeShowSelect(Map.MAP_NOID, Map.MAP_NOID, Map.MAP_NOID, true);
          } else if (id.isCenter()) {
            MapEdit.app.setViewMap(MapEdit.app.getViewMapX() - pIntsec.getMapPosX(),
                MapEdit.app.getViewMapY() - pIntsec.getMapPosY());
            if (MapEdit.app.getBackImage()) MapEdit.app.setBackMap(MapEdit.app.getBackMapX() - pIntsec.getMapPosX(),
                MapEdit.app.getBackMapY() - pIntsec.getMapPosY());
            pMap.setCenter(pIntsec.getMapPosX(), pIntsec.getMapPosY(), 0);
            
            // If intersection ID was changed, switch them on map.
            intsecIdNew = id.getIntsecId();
            if (intsecIdNew != pIntsec.getIntsecId()) {
              pIntsec = pMap.changeIntsecId(pIntsec, intsecIdNew);
              changeShowSelect(intsecIdNew, Map.MAP_NOID, Map.MAP_NOID, true);
            }
            showIntsec(pIntsec); // Redraw in advance because
            // redrawing whole window is
            // slow.
          } else { // "OK" is pressed
            OperationManager.getInstance().startOperation("Intersection.ChangeProperty");
            double[] coord = id.getCoordinate();
            pIntsec.setMapPos(coord[0], coord[1], coord[2]);
            
            int firstIntsecIdCon = id.FirstIntsecIdCon();
            if (firstIntsecIdCon != -1) pIntsec.setFirstIntsecIdCon(firstIntsecIdCon);
            
            // If intersection ID was changed, switch them on map.
            intsecIdNew = id.getIntsecId();
            if (intsecIdNew != pIntsec.getIntsecId()) {
              pIntsec = pMap.changeIntsecId(pIntsec, intsecIdNew);
              changeShowSelect(intsecIdNew, Map.MAP_NOID, Map.MAP_NOID, true);
            }
            showIntsec(pIntsec); // Redraw in advance because
            // redrawing whole window is
            // slow.
            pIntsec.setIntsecShape(id.getIntsecShape());
            OperationManager.getInstance().finishOperation();
          }
          repaintAll(true);
        }
        // qDebug("MapFrame::mouseReleaseEvent intsec dialog (%d, %d)",
        // id.x(), id.y());
        _intsecDialogX = id.getX();
        _intsecDialogY = id.getY();
      }
      
      // If edit mode is road mode or replace road mode, changes the mode
      // (with main window).
      else if (MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.road
          || MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.roadRepl)
        MapEdit.app.getMainWindow().setEditMode(MainWindow.EditMode.intsec);
    }
    
    // In case that an intersection was not selected
    else {
      // In case that a road was selected
      pRoad = getRoadAt(_clickDragX, _clickDragY);
      if (pRoad != null) {
        roadSelected = false;
        if (pRoad.getRoadId() == _roadIdSelect) roadSelected = true;
        intsecIdSmall = pRoad.getIntsec(Road.ROAD_IT_SMALL).getIntsecId();
        intsecIdLarge = pRoad.getIntsec(Road.ROAD_IT_LARGE).getIntsecId();
        if (intsecIdLarge == _intsecIdSelect)
          changeShowSelect(intsecIdLarge, intsecIdSmall, pRoad.getRoadId());
        else
          changeShowSelect(intsecIdSmall, intsecIdLarge, pRoad.getRoadId());
        showStatus(event.getX(), event.getY(), Map.MAP_NOID);
        
        // If edit mode is intersection mode, change mode (with main
        // windows)
        if (MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.intsec)
          MapEdit.app.getMainWindow().setEditMode(MainWindow.EditMode.road);
        
        // If edit mode is road mode, shows road editing dialog. Though
        // the mode is road replacing model, If road is already
        // selected, shows road editing dialog.
        else if (MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.road
            || (MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.roadRepl && roadSelected)) {
          RoadDialog rd = new RoadDialog(null);
          rd.init(pRoad);
          if (_roadDialogX != DIALOG_NOPOS) rd.setLocation(_roadDialogX, _roadDialogY);
          if (rd.exec() == Dialog.DialogCode.Accepted) {
            if (rd.isDelete()) {
              OperationManager.getInstance().startOperation("Road.Delete");
              pMap.deleteRoad(pRoad.getRoadId());
              OperationManager.getInstance().finishOperation();
              changeShowSelect(Map.MAP_NOID, Map.MAP_NOID, Map.MAP_NOID, true);
            } else if (rd.isDelIntsec()) {
              Intsec intsec1 = pRoad.getIntsec(Road.ROAD_IT_SMALL);
              Intsec intsec2 = pRoad.getIntsec(Road.ROAD_IT_LARGE);
              OperationManager.getInstance().startOperation("RoadAndIntersections.Delete");
              pMap.deleteRoad(pRoad.getRoadId());
              pMap.deleteIntsec(intsec1.getIntsecId());
              pMap.deleteIntsec(intsec2.getIntsecId());
              OperationManager.getInstance().finishOperation();
              changeShowSelect(Map.MAP_NOID, Map.MAP_NOID, Map.MAP_NOID, true);
            }
            repaintAll(true);
          }
          _roadDialogX = rd.getX();
          _roadDialogY = rd.getY();
        }
      }
      
      // In case that a road was not selected
      else {
        // If edit mode is intersection mode, makes new intersection and0
        // change selected element and checks error. Whole winodw will
        // not be redrawn here.
        if (MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.intsec) {
          OperationManager.getInstance().startOperation("Intersection.Create");
          pIntsec = pMap.createIntsec();
          x = getMapX(_clickDragX);
          y = getMapY(_clickDragY);
          
          if (pIntsec == null)
            JOptionPane.showMessageDialog(this, "Intersection ID is too large.", TITLE, JOptionPane.ERROR_MESSAGE);
          if (x < App.APP_POS_MIN || y < App.APP_POS_MIN)
            JOptionPane.showMessageDialog(this, "Max position is too small.", TITLE, JOptionPane.ERROR_MESSAGE);
          else if (x > App.APP_POS_MAX || y > App.APP_POS_MAX)
            JOptionPane.showMessageDialog(this, tr("Max position is too large."), TITLE, JOptionPane.ERROR_MESSAGE);
          else {
            pIntsec.setMapPos(x, y, 0);
            changeShowSelect(pIntsec.getIntsecId(), _intsecIdDest, _roadIdSelect);
            // showStatus() may not be necessary.
            showStatus(event.getX(), event.getY(), pIntsec.getIntsecId());
            pIntsec.checkError();
            showIntsec(pIntsec);
            // app.getMap()->debugTrace();
          }
          OperationManager.getInstance().finishOperation();
        }
      }
    }
  }
  
  /**
   * Mouse move event handling (ecept dragging)
   */
  @Override
  public void mouseMoved(MouseEvent event) {
    // Shows status and moves mouse cursor
    showStatus(event.getX(), event.getY());
    mouseMove(event.getX(), event.getY());
  }
  
  /**
   * Drag enter event handling
   */
  @Override
  public void dragEnter(DropTargetDragEvent event) {
    // Test self-drag. Starts drag.
    if (!event.isDataFlavorSupported(new DataFlavor(Object.class, ITEM_MINETYPE)) || event.getSource() != this) {
      // qDebug("MapFrame::dragEnterEvent ignore");
      event.rejectDrag();
      return;
    }
    // qDebug("MapFrame::dragEnterEvent accept");
    event.acceptDrag(DnDConstants.ACTION_MOVE);
  }
  
  /**
   * Mouse drag event handling
   */
  @Override
  public void mouseDragged(MouseEvent event) {
    double scrollMapX, scrollMapY;
    
    if (_clickDragButton != DragButton.none) {
      drag();
    }
    
    showStatus(event.getX(), event.getY());
    
    if (_dragedLabel != null)
      _dragedLabel.setLocation(event.getX() - Intsec.INTSEC_LABELSIZE_H, event.getY() - Intsec.INTSEC_LABELSIZE_H);
    
    // Drag processing. Changes road drag position.
    if (_dragType == DragType.intsec || _dragType == DragType.road || _dragType == DragType.roadRepl) {
      _dragRoadX = event.getX() - _offsetDragX;
      _dragRoadY = event.getY() - _offsetDragY;
      // qDebug("MapFrame::dragMoveEvent (%d, %d)", _dragRoadX,
      // _dragRoadY);
      repaint();
    } else if (_dragType == DragType.scroll) {
      scrollMapX = (event.getX() - _clickDragX) / MapEdit.app.getViewMagni();
      scrollMapY = (event.getY() - _clickDragY) / MapEdit.app.getViewMagni();
      MapEdit.app.setViewMap(_scrollBeginMapX - scrollMapX, _scrollBeginMapY + scrollMapY); // Y
      // Axial direction is reversed.
      // qDebug("MapFrame::dragMoveEvent scroll (%f, %f)", scrollMapX, scrollMapY);
      repaintAll();
    } else if (_dragType == DragType.range) {
      // Remove PopupMenu for right-mouse-button drag.
      if (_backupPopupMenu == null) {
        _backupPopupMenu = getComponentPopupMenu();
        setComponentPopupMenu(null);
      }
      _rangeSelectingRect.setBounds(_clickDragX, _clickDragY, event.getX() - _clickDragX, event.getY() - _clickDragY);
      repaint();
    }
    // qDebug("MapFrame::dragMoveEvent accept");
  }
  
  @Override
  public void dragExit(DropTargetEvent event) {
    // System.out.println("dragExit");
    // Do Nothing
  }
  
  @Override
  public void dragOver(DropTargetDragEvent arg0) {
    // System.out.println("dragOver");
    // Do Nothing
  }
  
  public void drop(MouseEvent event) {
    Intsec pIntsec;
    Intsec pIntsecDrop;
    Intsec pIntsecReplCon;
    Map pMap = MapEdit.app.getMap();
    double x, y;
    RefObject<Boolean> already = new RefObject<Boolean>(false);
    Road pRoad;
    
    if (event.getSource() == this) {
      return;
    }
    
    // If drag type is not "scroll", gets intersection.
    if (_dragType != DragType.scroll) {
      // qDebug("drop %d", _intsecIdDrag);
      pIntsec = pMap.getIntsec(_intsecIdDrag);
      if (pIntsec == null) {
        return;
      }
      
      // Sets a position for road dragging
      if (_dragType == DragType.intsec || _dragType == DragType.road || _dragType == DragType.roadRepl) {
        _dragRoadX = event.getX() - _offsetDragX;
        _dragRoadY = event.getY() - _offsetDragY;
      }
      
      // Moves a intersection
      if (_dragType == DragType.intsec) {
        x = getMapX(event.getX() - _offsetDragX);
        y = getMapY(event.getY() - _offsetDragY);
        if (x < App.APP_POS_MIN || y < App.APP_POS_MIN)
          JOptionPane.showMessageDialog(this, "Max position is too small.", TITLE, JOptionPane.ERROR_MESSAGE);
        else if (x > App.APP_POS_MAX || y > App.APP_POS_MAX)
          JOptionPane.showMessageDialog(this, "Max position is too large.", TITLE, JOptionPane.ERROR_MESSAGE);
        else {
          OperationManager.getInstance().startOperation("Intersection.SetMapPosition");
          pIntsec.setMapPos(x, y, pIntsec.getMapPosZ());
          OperationManager.getInstance().finishOperation();
        }
        // pMap.debugTrace();
      }
      
      // Makes a road
      else if (_dragType == DragType.road) {
        pIntsecDrop = getIntsecAt(_dragRoadX, _dragRoadY);
        if (pIntsecDrop != null && pIntsecDrop.getIntsecId() != _intsecIdDrag) {
          if (MapEdit.app.getMainWindow().isLane2()) {
            OperationManager.getInstance().startOperation("Road2.Create");
            pRoad = pMap.createRoad(pIntsec, pIntsecDrop, already);
            if (already.value.booleanValue()) {
              JOptionPane.showMessageDialog(this, "Section is already exist.", TITLE, JOptionPane.ERROR_MESSAGE);
            } else {
              changeShowSelect(_intsecIdDrag, pIntsecDrop.getIntsecId(), pRoad.getRoadId());
            }
            OperationManager.getInstance().finishOperation();
          } else {
            OperationManager.getInstance().startOperation("Road4.Create");
            pRoad = pMap.createRoad(pIntsec, pIntsecDrop, already);
            if (already.value.booleanValue()) {
              JOptionPane.showMessageDialog(this, "Section is already exist.", TITLE, JOptionPane.ERROR_MESSAGE);
            } else {
              pRoad.setLane4();
              changeShowSelect(_intsecIdDrag, pIntsecDrop.getIntsecId(), pRoad.getRoadId());
            }
            OperationManager.getInstance().finishOperation();
          }
          // pMap.debugTrace();
        }
      }
      
      // Replaces roads. Changes an intersection ID at top of a list.
      else if (_dragType == DragType.roadRepl) {
        pIntsecDrop = getIntsecAt(_dragRoadX, _dragRoadY);
        if (pIntsecDrop != null && pIntsecDrop.getIntsecId() != _intsecIdDrag
            && pIntsecDrop.getIntsecId() != _intsecIdReplCon) {
          pIntsecReplCon = pMap.getIntsec(_intsecIdReplCon);
          // Q_ASSERT(pIntsecReplCon!=null);
          if (pMap.getRoad(_intsecIdReplCon, pIntsecDrop.getIntsecId()) != null)
            JOptionPane.showMessageDialog(this, "Section is already exist.", TITLE, JOptionPane.ERROR_MESSAGE);
          else {
            pRoad = pMap.replaceRoad(pIntsec, pIntsecDrop, pIntsecReplCon);
            if (_intsecIdDrag == _intsecIdSelect)
              changeShowSelect(pIntsecDrop.getIntsecId(), _intsecIdDest, pRoad.getRoadId());
            else
              changeShowSelect(_intsecIdSelect, pIntsecDrop.getIntsecId(), pRoad.getRoadId());
          }
        }
      }
    }
  }
  
  /**
   * Drop event handling
   */
  @Override
  public void drop(DropTargetDropEvent event) {
    // Exit drop. Redrawing will be done in drag even handling.
    event.acceptDrop(DnDConstants.ACTION_MOVE);
    // or event.dropComplete(true);
  }
  
  @Override
  public void dropActionChanged(DropTargetDragEvent arg0) {
    System.out.println("dropActionChanged");
    // Do Nothing
  }
  
  /**
   * Starts drag operation.
   */
  private void drag() {
    Map pMap = MapEdit.app.getMap();
    IntsecCommon pic = pMap.getIntsecCommon();
    Intsec pIntsec;
    Intsec pIntsecReplCon;
    ImageIcon pixmapDrag = new ImageIcon();
    
    // Starts intersection dragging. If there is no intersection, starts scroll.
    _dragType = (_clickDragButton == DragButton.button1) ? DragType.scroll : DragType.range;
    pIntsec = getIntsecAt(_clickDragX, _clickDragY);
    if (pIntsec != null) {
      // If edit mode is intersection mode, move intersection. Flag should be specified after display changing or screen is move over a little.
      if (MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.intsec) {
        changeShowSelect(pIntsec.getIntsecId(), Map.MAP_NOID, Map.MAP_NOID);
        pixmapDrag = pIntsec.getPixmapLabel();
        _dragRoadX = getViewX(pIntsec.getMapPosX());
        _dragRoadY = getViewY(pIntsec.getMapPosY());
        _dragType = DragType.intsec;
      }
      
      // If edit mode is road mode, makes new road. Flag should be specified after display changing or screen is move over a little.
      else if (MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.road) {
        changeShowSelect(pIntsec.getIntsecId(), Map.MAP_NOID, Map.MAP_NOID);
        pixmapDrag = pic.getLabelPixmap(pic.getLabelPixmapId(Intsec.INTSEC_LT_DEST));
        _dragRoadX = _dragRoadConX = getViewX(pIntsec.getMapPosX());
        _dragRoadY = _dragRoadConY = getViewY(pIntsec.getMapPosY());
        _dragType = DragType.road;
      }
      
      // If edit mode is replace road mode, replaces the road.
      else if (MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.roadRepl) {
        if (_intsecIdSelect == Map.MAP_NOID || _intsecIdDest == Map.MAP_NOID || _roadIdSelect == Map.MAP_NOID) return;
        if (pIntsec.getIntsecId() == _intsecIdSelect)
          _intsecIdReplCon = _intsecIdDest;
        else if (pIntsec.getIntsecId() == _intsecIdDest)
          _intsecIdReplCon = _intsecIdSelect;
        else
          return;
        pixmapDrag = pIntsec.getPixmapLabel();
        pIntsecReplCon = pMap.getIntsec(_intsecIdReplCon);
        _dragRoadX = getViewX(pIntsec.getMapPosX());
        _dragRoadY = getViewY(pIntsec.getMapPosY());
        _dragRoadConX = getViewX(pIntsecReplCon.getMapPosX());
        _dragRoadConY = getViewY(pIntsecReplCon.getMapPosY());
        _dragType = DragType.roadRepl;
      }
    }
    
    // sets drag information
    if (_dragType == DragType.scroll || _dragType == DragType.range) {
      _intsecIdDrag = Map.MAP_NOID;
      _offsetDragX = _offsetDragY = 0;
      _scrollBeginMapX = MapEdit.app.getViewMapX();
      _scrollBeginMapY = MapEdit.app.getViewMapY();
    } else {
      _intsecIdDrag = pIntsec.getIntsecId();
      _offsetDragX = _clickDragX - getViewX(pIntsec.getMapPosX());
      _offsetDragY = _clickDragY - getViewY(pIntsec.getMapPosY());
      // qDebug("MapFrame.mouseMoveEvent %d (%d,%d) = (%d,%d) - (%d,%d)",
      // _intsecIdDrag, _offsetDragX, _offsetDragY, _clickDragX,
      // _clickDragY,
      // getViewX(pIntsec.getMapPosX()), getViewY(pIntsec.getMapPosY()));
    }
    
    // Adds dragged image icon to MapFrame
    _dragedLabel = new JLabel(pixmapDrag);
    add(_dragedLabel);
    Dimension size = _dragedLabel.getPreferredSize();
    _dragedLabel.setBounds(_clickDragX - Intsec.INTSEC_LABELSIZE_H, _clickDragY - Intsec.INTSEC_LABELSIZE_H, size.width,
        size.height);
    
    Point pointHotSpot = new Point();
    if (_dragType == DragType.scroll) {
      Cursor cursor;
      try {
        BufferedImage img = ImageIO.read(new File("icon/scroll_cursor.png"));
        Toolkit kit = Toolkit.getDefaultToolkit();
        cursor = kit.createCustomCursor(img, new Point(0, 0), "scroll_cursor");
      } catch (IOException e) {
        cursor = new Cursor(Cursor.HAND_CURSOR);
      }
      setCursor(cursor);
    } else if (_dragType == DragType.range) {
      // Do Nothing
    } else {
      pointHotSpot.x = _clickDragX - pIntsec.getLabelPosX();
      pointHotSpot.y = _clickDragY - pIntsec.getLabelPosY();
      
      if (pIntsec.getIntsecId() == _intsecIdSelect)
        pIntsec.showLabel(Intsec.INTSEC_LT_SELECT, true);
      else
        pIntsec.showLabel(Intsec.INTSEC_LT_DEST, true);
    }
    _clickDragButton = DragButton.none;
    _dargging = true;
    // qDebug("mousepress end %d", childLabel.getIntsecId());
  }
  
  /**
   * Exits drag operation. Redraws windows after clearing drag type.
   */
  private void exitDrag() {
    _dargging = false;
    _dragWholePixmap = null;
    _dragedLabel.setVisible(false);
    remove(_dragedLabel);
    _dragedLabel = null;
    if (_dragType == DragType.scroll) {
      _dragType = DragType.none;
      setCursor(new Cursor(Cursor.DEFAULT_CURSOR));
    } else if (_dragType == DragType.range) {
      _dragType = DragType.none;
      
      // Search intersections in selecting range.
      Rectangle2D.Double rectInMap = getRectangleInMap(_rangeSelectingRect);
      Searcher searcher = new RectangluarAreaSearcher(rectInMap.x, rectInMap.y, rectInMap.width, rectInMap.height,
          true);
      searcher.search();
      Searcher.Result result = searcher.getResult();
      
      if (result.hasIntsecsToRemove() || result.hasRoadsToRemove()) {
        _rangeSelectedRect = new Rectangle(_rangeSelectingRect);
        
        // Hide _rangeSelectingRect and show _rangeSelectedRect.
        _rangeSelectingRect.setBounds(0, 0, 0, 0);
        repaintAll(true);
        
        if (JOptionPane.showConfirmDialog(this, "Are you sure to delete items outside the selection?", "MapEditor",
            JOptionPane.OK_CANCEL_OPTION) == JOptionPane.OK_OPTION) {
          Searcher outsideSearcher = new RectangluarAreaSearcher(rectInMap.x, rectInMap.y, rectInMap.width,
              rectInMap.height, false);
          outsideSearcher.search();
          Searcher.Result outsideResult = outsideSearcher.getResult();
          
          Map map = MapEdit.app.getMap();
          BulkRemoveFilter filter = new BulkRemoveFilter();
          OperationManager.getInstance().startOperation("RoadAndIntersections.BulkRemove");
          filter.bulkRemove(map, outsideResult.getIntsecsToRemove(), outsideResult.getRoadsToRemove());
          OperationManager.getInstance().finishOperation();
        }
        
        // Cancel range select.
        _rangeSelectedRect = null;
        repaintAll(true);
      } else {
        _rangeSelectingRect.setBounds(0, 0, 0, 0);
        repaintAll(true);
      }
    } else {
      _dragType = DragType.none;
      repaintAll(true);
    }
  }
  
  // Zoom in/out operation-------------------------------------------------------
  
  // Zoom in/out.A positive value means zoom in.
  public boolean zoomInOut(int numSteps) {
    int step;
    double viewMagni, offsetMapX, offsetMapY;
    
    viewMagni = MapEdit.app.getViewMagni();
    offsetMapX = getWidth() / viewMagni / 2;
    offsetMapY = getHeight() / viewMagni / 2;
    // qDebug("MapFrame::ZoomInOut step %d magni %f", numSteps, viewMagni);
    if (numSteps > 0) {
      if (viewMagni >= App.APP_MAGNI_MAX) return false;
      for (step = 0; step < numSteps; step++)
        viewMagni += viewMagni * VIEWMAGNI_CHANGE;
      if (viewMagni > App.APP_MAGNI_MAX) viewMagni = App.APP_MAGNI_MAX;
    } else if (numSteps < 0) {
      if (viewMagni <= App.APP_MAGNI_MIN) return false;
      numSteps = -numSteps;
      for (step = 0; step < numSteps; step++)
        viewMagni -= viewMagni * VIEWMAGNI_CHANGE;
      if (viewMagni < App.APP_MAGNI_MIN) viewMagni = App.APP_MAGNI_MIN;
    } else
      return false;
    MapEdit.app.setViewMagni(viewMagni);
    // qDebug("MapFrame::ZoomInOut move (%f,%f) - offset (%f,%f) + offset prev (%f,%f)",
    // app.getViewMapX(), app.getViewMapY(),
    // (double)width() / viewMagni / 2, (double)height() / viewMagni / 2,
    // offsetMapX, offsetMapY);
    MapEdit.app.setViewMap(MapEdit.app.getViewMapX() - getWidth() / viewMagni / 2 + offsetMapX,
        MapEdit.app.getViewMapY() - getHeight() / viewMagni / 2 + offsetMapY);
    repaintAll();
    return true;
  }
  
  /**
   * Mouse wheel event handling
   */
  @Override
  public void mouseWheelMoved(MouseWheelEvent event) {
    int numSteps = -event.getWheelRotation();
    zoomInOut(numSteps);
  }
  
  @Override
  public void componentHidden(ComponentEvent event) {
    // Do Nothing
  }
  
  @Override
  public void componentMoved(ComponentEvent event) {
    // Do Nothing
    
  }
  
  @Override
  public void componentResized(ComponentEvent event) {
    repaintAll();
  }
  
  @Override
  public void componentShown(ComponentEvent event) {
    // Do Nothing
  }
  
  // Drawing operation-------------------------------------------------------
  
  /**
   * Loads background image. If the path is relative, Setup file will be needed. If loading failed, anything does not be shown. It may occurred error on Windows.
   * @param pImageFile
   * @param pSetupFile
   * @return
   */
  public boolean loadBackImage(final String pImageFile, final String pSetupFile) {
    return loadBackImage(pImageFile, pSetupFile, null);
  }
  
  public boolean loadBackImage(final String pImageFile, final String pSetupFile, RefObject<Boolean> pNoSetupError) {
    File fileInfo;
    String imageFile;
    BufferedImage image;
    
    if (pNoSetupError != null) pNoSetupError.value = false;
    if (pImageFile.charAt(0) == '/')
      imageFile = pImageFile;
    else if (!pImageFile.isEmpty() && 3 < pImageFile.length() && pImageFile.charAt(1) == ':')
      // Lower limit character numbers of image file absolute path is 4 like "C:\a".
      imageFile = pImageFile;
    else if (pSetupFile.isEmpty()) {
      if (pNoSetupError != null) pNoSetupError.value = true;
      return false;
    } else {
      fileInfo = new File(pSetupFile);
      imageFile = fileInfo.getParentFile().getAbsolutePath() + "/" + pImageFile;
    }
    
    try {
      image = ImageIO.read(new File(imageFile));
    } catch (IOException e) {
      return false;
    }
    _backPixmap = image;
    return true;
  }
  
  /**
   * Draw whole objects including background image and labels. Checks errors.
   */
  public void repaintAll() {
    repaintAll(false, false);
  }
  
  /**
   * Draw whole objects including background image and labels.
   * @param checkError
   */
  public void repaintAll(boolean checkError) {
    repaintAll(checkError, false);
  }
  
  /**
   * Draw whole objects including background image and labels.
   * @param checkError
   * @param clearSelect
   */
  public void repaintAll(boolean checkError, boolean clearSelect) {
    Map pMap = MapEdit.app.getMap();
    RefObject<Iterator<Integer>> imi = new RefObject<Iterator<Integer>>(null);
    Intsec pIntsec;
    RefObject<Iterator<Integer>> rmi = new RefObject<Iterator<Integer>>(null);
    Road pRoad;
    
    // qDebug("MapFrame::repaintAll");
    if (clearSelect) _intsecIdSelect = _intsecIdDest = _roadIdSelect = Map.MAP_NOID;
    pIntsec = pMap.nextIntsec(imi, true);
    while (pIntsec != null) {
      if (checkError) pIntsec.checkError();
      showIntsec(pIntsec);
      pIntsec = pMap.nextIntsec(imi);
    }
    if (checkError) {
      pRoad = pMap.nextRoad(rmi, true);
      while (pRoad != null) {
        pRoad.checkError();
        pRoad = pMap.nextRoad(rmi);
      }
    }
    repaint();
  }
  
  /**
   * Shows status. If there is ID data, shows it.
   * @param viewX
   * @param viewY
   */
  public void showStatus(int viewX, int viewY) {
    showStatus(viewX, viewY, Map.MAP_NOID);
  }
  
  public void showStatus(int viewX, int viewY, int intsecId) {
    StringBuilder sb = new StringBuilder();
    
    sb.append("(").append((int) getMapX(viewX)).append(",").append((int) getMapY(viewY)).append(")");
    // Edit mode should be simple view mode to get intersection ID. So we removes the ID.
    if (intsecId != Map.MAP_NOID && MapEdit.app.getMainWindow().getEditMode() != MainWindow.EditMode.large)
      sb.append(" ID ").append(intsecId);
    if (_intsecIdSelect != Map.MAP_NOID) {
      Road road = null;
      if (_intsecIdDest != Map.MAP_NOID) road = MapEdit.app.getMap().getRoad(_intsecIdSelect, _intsecIdDest);
      if (road == null)
        sb.append(" Select ID ").append(_intsecIdSelect);
      else {
        int itSelect = road.getIntsecType(_intsecIdSelect);
        int itDest = road.getIntsecType(_intsecIdDest);
        sb.append(" Select ID (Lane) ").append(_intsecIdSelect).append(" (")
            .append(road.getLane(itSelect, Road.ROAD_LT_IN)).append(") -> ").append(_intsecIdDest).append(" (")
            .append(road.getLane(itDest, Road.ROAD_LT_OUT)).append(") / ").append(_intsecIdDest).append(" (")
            .append(road.getLane(itDest, Road.ROAD_LT_IN)).append(") -> ").append(_intsecIdSelect).append(" (")
            .append(road.getLane(itSelect, Road.ROAD_LT_OUT)).append(") Distance ").append((int) road.getDistance());
      }
    }
    MapEdit.app.getMainWindow().setStatusBar(sb.toString());
  }
  
  /**
   * Change selecting status and shows it. You can select whether to do redrawing or not.
   * @param intsecIdSelect
   * @param intsecIdDest
   * @param roadIdSelect
   */
  public void changeShowSelect(int intsecIdSelect, int intsecIdDest, int roadIdSelect) {
    changeShowSelect(intsecIdSelect, intsecIdDest, roadIdSelect, false);
  }
  
  public void changeShowSelect(int intsecIdSelect, int intsecIdDest, int roadIdSelect, boolean noRepaint) {
    Map pMap = MapEdit.app.getMap();
    int intsecIdPrev;
    
    MapEdit.app.shMem().set(intsecIdSelect, intsecIdDest);
    
    if (intsecIdSelect != _intsecIdSelect) {
      intsecIdPrev = _intsecIdSelect;
      
      class SetIntsecIdSelectTask implements Task {
        protected MapFrame target;
        protected int intsecIdSelect;
        protected int prevValue;
        
        protected SetIntsecIdSelectTask(MapFrame target, int intsecIdSelect) {
          this.target = target;
          this.intsecIdSelect = intsecIdSelect;
        }
        
        @Override
        public void redo() {
          this.prevValue = this.target._intsecIdSelect;
          this.target._intsecIdSelect = this.intsecIdSelect;
        }
        
        @Override
        public void undo() {
          this.target._intsecIdSelect = this.prevValue;
        }
      }
      Task task = new SetIntsecIdSelectTask(this, intsecIdSelect);
      task.redo();
      OperationManager.getInstance().addTask(task);
      
      if (intsecIdPrev != Map.MAP_NOID) showIntsec(pMap.getIntsec(intsecIdPrev));
      if (_intsecIdSelect != Map.MAP_NOID) showIntsec(pMap.getIntsec(_intsecIdSelect));
    }
    if (intsecIdDest != _intsecIdDest) {
      intsecIdPrev = _intsecIdDest;
      
      class SetIntsecIdDestTask implements Task {
        protected MapFrame target;
        protected int intsecIdDest;
        protected int prevValue;
        
        protected SetIntsecIdDestTask(MapFrame target, int intsecIdDest) {
          this.target = target;
          this.intsecIdDest = intsecIdDest;
        }
        
        @Override
        public void redo() {
          this.prevValue = this.target._intsecIdDest;
          this.target._intsecIdDest = this.intsecIdDest;
        }
        
        @Override
        public void undo() {
          this.target._intsecIdDest = this.prevValue;
        }
      }
      Task task1 = new SetIntsecIdDestTask(this, intsecIdDest);
      task1.redo();
      OperationManager.getInstance().addTask(task1);
      
      if (intsecIdPrev != Map.MAP_NOID) showIntsec(pMap.getIntsec(intsecIdPrev));
      if (_intsecIdDest != Map.MAP_NOID) showIntsec(pMap.getIntsec(_intsecIdDest));
      
      Task task2 = new SetIntsecIdDestTask(this, intsecIdDest);
      task2.redo();
      OperationManager.getInstance().addTask(task2);
    }
    if (roadIdSelect != _roadIdSelect) {
      class SetRoadIdSelectTask implements Task {
        protected MapFrame target;
        protected int roadIdSelect;
        protected int prevValue;
        
        protected SetRoadIdSelectTask(MapFrame target, int roadIdSelect) {
          this.target = target;
          this.roadIdSelect = roadIdSelect;
        }
        
        @Override
        public void redo() {
          this.prevValue = this.target._roadIdSelect;
          this.target._roadIdSelect = this.roadIdSelect;
        }
        
        @Override
        public void undo() {
          this.target._roadIdSelect = this.prevValue;
        }
      }
      Task task = new SetRoadIdSelectTask(this, roadIdSelect);
      task.redo();
      OperationManager.getInstance().addTask(task);
    }
    if (!noRepaint) repaint();
  }
  
  /**
   * Paint event handling
   */
  @Override
  public void paintComponent(Graphics g) {
    super.paintComponent(g);
    Graphics painter = g;
    Graphics painterDRP = null;
    Map pMap = MapEdit.app.getMap();
    RefObject<Integer> intsecIdCon = new RefObject<Integer>(0);
    Intsec pIntsec;
    Intsec pIntsecCon;
    Road pRoad;
    RefObject<Iterator<Integer>> irmi = new RefObject<Iterator<Integer>>(null);
    
    // qDebug("MapFrame::paintEvent (%d,%d)-(%d,%d)", event.rect().right(),
    // event.rect().top(), event.rect().left(), event.rect().bottom());
    // qDebug("MapFrame::paintEvent back pixmap (%d,%d)-%d",_backPixmap.size().width(), _backPixmap.size().height(), _backPixmap.isNull());
    
    // If intersection is dragged, draws the connected road. If road is dragged, draw dragging line. The other case redraw as-is.
    //   Draw dragging line on Neutral window in whole image or drawing speed becomes very slow in drawing meny lines.
    if (_dragType == DragType.intsec || _dragType == DragType.road || _dragType == DragType.roadRepl
        || _dragType == DragType.range) {
      // qDebug("MapFrame::paintEvent _dragWholePixmap (%d,%d)-%d", _dragWholePixmap.width(), _dragWholePixmap.height(), _dragWholePixmap.isNull());
      if (_dragWholePixmap == null) {
        // qDebug("MapFrame::paintEvent create whole pixmap");
        _dragWholePixmap = new BufferedImage(getWidth(), getHeight(), BufferedImage.TYPE_INT_ARGB);
        painterDRP = _dragWholePixmap.createGraphics();
        paintCore(painterDRP);
        painterDRP.dispose();
      }
      painter.drawImage(_dragWholePixmap, 0, 0, getWidth(), getHeight(), this);
      if (_dragType == DragType.intsec) {
        // qDebug("MapFrame::paintEvent drag intsec %d", _intsecIdDrag);
        pIntsec = pMap.getIntsec(_intsecIdDrag);
        // Q_ASSERT(pIntsec != null);
        pRoad = pIntsec.nextRoad(irmi, true, intsecIdCon);
        while (pRoad != null) {
          // qDebug("MapFrame::paintEvent drag intsec road %d-%d",_intsecIdDrag, intsecIdCon);
          pIntsecCon = pMap.getIntsec(intsecIdCon.value.intValue());
          // Q_ASSERT(pIntsecCon != null);
          drawLine(painter, _dragRoadX, _dragRoadY, getViewX(pIntsecCon.getMapPosX()),
              getViewY(pIntsecCon.getMapPosY()), DrawLineType.selected, pRoad.isLaneOver4(), pRoad.isError());
          pRoad = pIntsec.nextRoad(irmi, false, intsecIdCon);
        }
      } else if (_dragType == DragType.road) {
        // qDebug("MapFrame::paintEvent road line (%d, %d)-(%d, %d)",_dragRoadX, _dragRoadY, _dragRoadConX, _dragRoadConY);
        drawLine(painter, _dragRoadX, _dragRoadY, _dragRoadConX, _dragRoadConY, DrawLineType.selected,
            !MapEdit.app.getMainWindow().isLane2());
      } else if (_dragType == DragType.roadRepl) {
        pRoad = pMap.getRoad(_intsecIdDrag, _intsecIdReplCon);
        // qDebug("MapFrame::paintEvent road repl %d-%d", _intsecIdDrag,_intsecIdReplCon);
        if (pRoad != null) {
          // qDebug("MapFrame::paintEvent road repl line (%d, %d)-(%d, %d)", _dragRoadX, _dragRoadY, _dragRoadConX, _dragRoadConY);
          drawLine(painter, _dragRoadX, _dragRoadY, _dragRoadConX, _dragRoadConY, DrawLineType.selected,
              pRoad.isLaneOver4(), pRoad.isError());
        } else {
          // qDebug("MapFrame::paintEvent road repl null line (%d, %d)-(%d, %d)", _dragRoadX, _dragRoadY, _dragRoadConX, _dragRoadConY);
          drawLine(painter, _dragRoadX, _dragRoadY, _dragRoadConX, _dragRoadConY, DrawLineType.selected); // For a last moment
        }
      } else if (_dragType == DragType.range) {
        // Search intersections in selecting range.
        Rectangle2D.Double rectInMap = getRectangleInMap(_rangeSelectingRect);
        Searcher searcher = new RectangluarAreaSearcher(rectInMap.x, rectInMap.y, rectInMap.width, rectInMap.height,
            true);
        searcher.search();
        Searcher.Result result = searcher.getResult();
        
        if (MapEdit.app.getMainWindow().getEditMode() != MainWindow.EditMode.large) {
          // Set all intsec icons to normal
          pIntsec = pMap.nextIntsec(irmi, true);
          while (pIntsec != null) {
            pIntsec.showLabel(Intsec.INTSEC_LT_NORMAL);
            pIntsec = pMap.nextIntsec(irmi);
          }
          
          // Set selected intsec's icon to select
          for (Intsec intsec : result.getIntsecsToRemove()) {
            intsec.showLabel(Intsec.INTSEC_LT_SELECT);
          }
        } else {
          // Set selected intsec as selected color
          Graphics2D pp = (Graphics2D) painter;
          pp.setColor(MakeColor("#0000FF"));
          for (Intsec intsec : result.getIntsecsToRemove()) {
            int viewX = getViewX(intsec.getMapPosX()) - 3;
            int viewY = getViewY(intsec.getMapPosY()) - 3;
            pp.fillRect(viewX, viewY, 6, 6);
            pp.drawRect(viewX, viewY, 6, 6);
          }
        }
        
        // Show selected roads
        for (Road road : result.getRoadsToRemove()) {
          Intsec intsecSmall = road.getIntsec(Road.ROAD_IT_SMALL);
          Intsec intsecLarge = road.getIntsec(Road.ROAD_IT_LARGE);
          int sx = getViewX(intsecSmall.getMapPosX());
          int sy = getViewY(intsecSmall.getMapPosY());
          int ex = getViewX(intsecLarge.getMapPosX());
          int ey = getViewY(intsecLarge.getMapPosY());
          drawLine(painter, sx, sy, ex, ey, DrawLineType.selected);
        }
        
        // Show rang-selection rectangle
        drawRect(painter, _rangeSelectingRect.x, _rangeSelectingRect.y, _rangeSelectingRect.width,
            _rangeSelectingRect.height, false);
      }
    } else {
      // qDebug("MapFrame::paintEvent normal");
      paintCore(g);
    }
  }
  
  /**
   * Shows intersection and change label based on selection state (ID numbers are not shown in this method).
   * @param pIntsec
   */
  private void showIntsec(Intsec pIntsec) {
    int intsecId;
    
    // If intersection is null, do nothing.
    if (pIntsec == null) return;
    if (!isViewArea(pIntsec) || MapEdit.app.getMainWindow().getEditMode() == MainWindow.EditMode.large) {
      // System.out.println("hide label " + String.valueOf(pIntsec.getIntsecId()));
      pIntsec.hideLabel();
    } else {
      // System.out.println("show label " + String.valueOf(pIntsec.getIntsecId()));
      intsecId = pIntsec.getIntsecId();
      if (intsecId == _intsecIdSelect)
        pIntsec.showLabel(Intsec.INTSEC_LT_SELECT);
      else if (intsecId == _intsecIdDest)
        pIntsec.showLabel(Intsec.INTSEC_LT_DEST);
      else
        pIntsec.showLabel(Intsec.INTSEC_LT_NORMAL);
    }
  }
  
  /***
   * Check inside of display area
   * @param pIntsec
   * @return
   */
  private boolean isViewArea(Intsec pIntsec) {
    int viewX, viewY;
    
    if (pIntsec == null) return false;
    viewX = getViewX(pIntsec.getMapPosX());
    viewY = getViewY(pIntsec.getMapPosY());
    if (viewX < 0 - getWidth() / 2)
      return false;
    else if (viewY < 0 - getHeight() / 2)
      return false;
    else if (viewX > getWidth() * 3 / 2)
      return false;
    else if (viewY > getHeight() * 3 / 2) return false;
    return true;
  }
  
  private void paintCore(Graphics g) {
    Map pMap;
    double viewBackMagni;
    RefObject<Iterator<Integer>> imi = new RefObject<Iterator<Integer>>(null);
    Intsec pIntsec;
    StringBuilder sb = new StringBuilder();
    int viewX, viewY;
    RefObject<Iterator<Integer>> rmi = new RefObject<Iterator<Integer>>(null);
    Road pRoad;
    DrawLineType drawLineType;
    
    Graphics2D pp = (Graphics2D) g;
    
    // Fill background for dragging
    pp.setColor(Color.gray);
    pp.fillRect(0, 0, getWidth(), getHeight());
    
    // Draw background image
    if (MapEdit.app.getBackImage() && (_backPixmap != null)) {
      // ViewMagni - View magnification (display/map, m/pixel)
      // BackMagni - Background image magnification (map/background,
      // pixel/m)
      viewBackMagni = MapEdit.app.getBackMagni() * MapEdit.app.getViewMagni(); // view
      // /
      // back
      
      // viewMapX, viewMapY - Position of displayed map (Lower-left, m)
      // backMapX, backMapY - Position Background image in map
      // (Lower-left, m)
      int left = (int) ((MapEdit.app.getViewMapX() - MapEdit.app.getBackMapX()) / MapEdit.app.getBackMagni());
      int bottom = _backPixmap.getHeight()
          - (int) ((MapEdit.app.getViewMapY() - MapEdit.app.getBackMapY()) / MapEdit.app.getBackMagni());
      int right = left + (int) (getWidth() / viewBackMagni);
      int top = bottom - (int) (getHeight() / viewBackMagni);
      
      // Note:Image in range from (lef, top) to (right, bottom) will be
      // fit to whole-panel.
      double scaleW = (double) getWidth() / (double) (right - left);
      double scaleH = (double) getHeight() / (double) (bottom - top);
      int w = _backPixmap.getWidth(null);
      int h = _backPixmap.getHeight(null);
      g.drawImage(_backPixmap, (int) (-left * scaleW), (int) (-top * scaleH), (int) (w * scaleW), (int) (h * scaleH),
          this);
    }
    
    // Draw a renge-selected rectangle
    if (_rangeSelectedRect != null) {
      drawRect(pp, _rangeSelectedRect.x, _rangeSelectedRect.y, _rangeSelectedRect.width, _rangeSelectedRect.height,
          true);
    }
    
    // Draw all roads
    pMap = MapEdit.app.getMap();
    pRoad = pMap.nextRoad(rmi, true);
    while (pRoad != null) {
      if (pRoad.getRoadId() == _roadIdSelect) {
        if (_dragType == DragType.roadRepl) {
          // qDebug("MapFrame::paint drag road replace selected");
          drawLineType = DrawLineType.selectedDark;
        } else
          drawLineType = DrawLineType.selected;
      } else
        drawLineType = DrawLineType.normal;
      if (_dragType == DragType.intsec) {
        // qDebug("MapFrame::paint drag intsec road");
        if (pRoad.getIntsec(Road.ROAD_IT_SMALL).getIntsecId() == _intsecIdDrag
            || pRoad.getIntsec(Road.ROAD_IT_LARGE).getIntsecId() == _intsecIdDrag) {
          // qDebug("MapFrame::paint drag intsec road selected");
          drawLineType = DrawLineType.selectedDark;
        }
      }
      // qDebug("MapFrame::paint road (%d,%d) drag %d lineType:%d",
      // pRoad.getIntsec(ROAD_IT_SMALL).getIntsecId(),
      // pRoad.getIntsec(ROAD_IT_LARGE).getIntsecId(), _intsecIdDrag,
      // drawLineType);
      if (isViewArea(pRoad.getIntsec(Road.ROAD_IT_SMALL)) || isViewArea(pRoad.getIntsec(Road.ROAD_IT_LARGE)))
        drawLine(pp, getViewX(pRoad.getIntsec(Road.ROAD_IT_SMALL).getMapPosX()),
            getViewY(pRoad.getIntsec(Road.ROAD_IT_SMALL).getMapPosY()),
            getViewX(pRoad.getIntsec(Road.ROAD_IT_LARGE).getMapPosX()),
            getViewY(pRoad.getIntsec(Road.ROAD_IT_LARGE).getMapPosY()), drawLineType, pRoad.isLaneOver4(),
            pRoad.isError());
      pRoad = pMap.nextRoad(rmi);
    }
    
    // Draw intersection ID (or point in simple view mode)
    if (MapEdit.app.getShowId()) {
      pIntsec = pMap.nextIntsec(imi, true);
      while (pIntsec != null) {
        if (pIntsec.getIntsecId() == 22 || pIntsec.getIntsecId() == 23) {
          int xxx = 0;
        }
        
        if (isViewArea(pIntsec)) {
          if (MapEdit.app.getMainWindow().getEditMode() != MainWindow.EditMode.large) {
            sb.setLength(0);
            sb.append(pIntsec.getIntsecId());
            viewX = getViewX(pIntsec.getMapPosX()) + Intsec.INTSEC_LABELSIZE_H + 2;
            viewY = getViewY(pIntsec.getMapPosY()) + Intsec.INTSEC_LABELSIZE_H + 2;
            
            pp.setColor(MakeColor("#FFFFFF"));
            pp.drawString(sb.toString(), viewX - 1, viewY + 1);
            pp.drawString(sb.toString(), viewX - 1, viewY - 1);
            pp.drawString(sb.toString(), viewX + 1, viewY - 1);
            pp.drawString(sb.toString(), viewX + 1, viewY + 1);
            pp.setColor(MakeColor("#0000FF"));
            pp.drawString(sb.toString(), viewX, viewY);
          } else {
            viewX = getViewX(pIntsec.getMapPosX()) - 2;
            viewY = getViewY(pIntsec.getMapPosY()) - 2;
            String colorName;
            if (pIntsec.getIntsecId() == _intsecIdSelect) {
              if (pIntsec.isError())
                colorName = "#FF00FF";
              else
                colorName = "#0000FF";
            } else {
              if (pIntsec.isError())
                colorName = "#FF0000";
              else
                colorName = "#000000";
            }
            
            pp.setColor(MakeColor(colorName));
            pp.fillRect(viewX, viewY, 4, 4);
            pp.drawRect(viewX, viewY, 4, 4);
          }
        }
        pIntsec = pMap.nextIntsec(imi);
      }
    }
  }
  
  /**
   * Draw a line
   *
   * @param g
   * @param viewX1
   * @param viewY1
   * @param viewX2
   * @param viewY2
   * @param drawLineType
   */
  private void drawLine(Graphics g, int viewX1, int viewY1, int viewX2, int viewY2, DrawLineType drawLineType) {
    drawLine(g, viewX1, viewY1, viewX2, viewY2, drawLineType, false, false);
  }
  
  private void drawLine(Graphics g, int viewX1, int viewY1, int viewX2, int viewY2, DrawLineType drawLineType,
      boolean bold) {
    drawLine(g, viewX1, viewY1, viewX2, viewY2, drawLineType, bold, false);
  }
  
  private void drawLine(Graphics g, int viewX1, int viewY1, int viewX2, int viewY2, DrawLineType drawLineType,
      boolean bold, boolean error) {
    Graphics2D pp = (Graphics2D) g;
    
    // Sets pen width
    BasicStroke stroks;
    if (!MapEdit.app.getClearView()) {
      if (!bold)
        stroks = new BasicStroke(2);
      else
        stroks = new BasicStroke(3);
    } else {
      stroks = new BasicStroke(1);
    }
    pp.setStroke(stroks);
    
    if (MapEdit.app.getMainWindow().getEditMode() != MainWindow.EditMode.large) {
      if (drawLineType == DrawLineType.normal)
        setPenColor(g, Color.white, MakeColor("#FFC0C0"), error);
      else if (drawLineType == DrawLineType.selected)
        setPenColor(g, MakeColor("#80FFFF"), MakeColor("#FFC0FF"), error);
      else
        setPenColor(g, MakeColor("#60C0C0"), MakeColor("#C0C0C0"), error);
      
      if (Math.abs(viewX1 - viewX2) > Math.abs(viewY1 - viewY2))
        pp.drawLine(viewX1, viewY1 - 1, viewX2, viewY2 - 1);
      else if ((viewX1 - viewX2) * (viewY1 - viewY2) <= 0)
        pp.drawLine(viewX1 - 1, viewY1, viewX2 - 1, viewY2);
      else
        pp.drawLine(viewX1 + 1, viewY1, viewX2 + 1, viewY2);
    }
    
    if (drawLineType == DrawLineType.normal)
      setPenColor(g, Color.black, MakeColor("#FF0000"), error);
    else if (drawLineType == DrawLineType.selected)
      setPenColor(g, MakeColor("#0000FF"), MakeColor("#FF00FF"), error);
    else
      setPenColor(g, MakeColor("#0000C0"), MakeColor("#C000C0"), error);
    
    pp.drawLine(viewX1, viewY1, viewX2, viewY2);
  }
  
  private void drawRect(Graphics g, int viewX, int viewY, int viewWidth, int viewHeight, boolean isFill) {
    // Negative width/height rectangle will be invisible.
    // So we change x/y and width/height to show rectangle.
    if (viewWidth < 0) {
      viewX += viewWidth;
      viewWidth *= -1;
    }
    if (viewHeight < 0) {
      viewY += viewHeight;
      viewHeight *= -1;
    }
    
    // Draw rectangle
    Graphics2D pp = (Graphics2D) g;
    if (isFill) {
      pp.setColor(new Color(125, 125, 125, 125));
      pp.fillRect(viewX, viewY, viewWidth, viewHeight);
    }
    pp.setStroke(new BasicStroke(2, BasicStroke.CAP_BUTT, BasicStroke.JOIN_BEVEL, 1.0f, new float[] { 10.0f }, 0.0f));
    pp.setColor(Color.black);
    pp.drawRect(viewX, viewY, viewWidth, viewHeight);
  }
  
  /**
   * Sets pen color
   *
   * @param g
   * @param color
   * @param colorError
   * @param error
   */
  private void setPenColor(Graphics g, Color color, Color colorError, boolean error) {
    if (!error)
      g.setColor(color);
    else
      g.setColor(colorError);
  }
  
  /**
   * @brief Makes Color object from hex string indicating a color.
   * @param[in] colorStr "#FFFFFF" format string
   * @return Color object
   */
  private static Color MakeColor(String colorStr) {
    return new Color(Integer.valueOf(colorStr.substring(1, 3), 16), Integer.valueOf(colorStr.substring(3, 5), 16),
        Integer.valueOf(colorStr.substring(5, 7), 16));
  }
  
  // TODO A wrapper function that imitates Qt-Linguist tr(). It should be
  // implemented with ResourceBundle.
  private static String tr(String source) {
    return source;
  }
  
  @Override
  public void updateOperationManager() {
    MainWindow window = MapEdit.app.getMainWindow();
    OperationManager operationManager = OperationManager.getInstance();
    if (window != null && operationManager != null) {
      window.enableUndoMenuItem(operationManager.isUndoable());
      window.enableRedoMenuItem(operationManager.isRedoable());
    }
  }
}
