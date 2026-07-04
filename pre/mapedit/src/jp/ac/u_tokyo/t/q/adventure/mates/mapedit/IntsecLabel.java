package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.Component;
import java.awt.event.MouseEvent;
import java.awt.event.MouseListener;
import java.awt.event.MouseMotionListener;

import javax.swing.Icon;
import javax.swing.JLabel;

public class IntsecLabel extends JLabel implements MouseListener, MouseMotionListener {
	private static final long serialVersionUID = 1L;
	private int         _intsecId; // Intersection ID
    private int         _labelPixmapId; // Label image ID

    public IntsecLabel(int intsecId){
        _intsecId = intsecId;
        _labelPixmapId = Intsec.LPID_NONE;
        addMouseListener(this);
        addMouseMotionListener(this);
        //DragSource ds = new DragSource();
		//ds.createDefaultDragGestureRecognizer(this, DnDConstants.ACTION_MOVE, (MapFrame)parent);
	}

    public void terminate(){
    	//setVisible(false);
    	class IntsecLabelTerminateTask implements Task {
    		protected IntsecLabel target;
    		protected IntsecLabelTerminateTask (IntsecLabel target) {
    			this.target = target;
    		}
    		public void redo () {
    			this.target.setVisible(false);
    		}
    		public void undo () {
    			this.target.setVisible(true);
    		}
    	};
    	Task terminateTask = new IntsecLabelTerminateTask (this);
    	terminateTask.redo();
    	OperationManager.getInstance().addTask(terminateTask);
    }

    /**
     * Sets label image. If specified image is the same of the current image, do nothing.
     * @param labelType
     */
	public void setLabelPixmap(int labelType){
		setLabelPixmap(labelType, false, false);
	}
	public void setLabelPixmap(int labelType, boolean error){
		setLabelPixmap(labelType, error, false);
	}
	public void setLabelPixmap(int labelType, boolean error, boolean dragPrev) {
		int labelPixmapId;
		IntsecCommon pic = MapEdit.app.getMap().getIntsecCommon();

		// Q_ASSERT(labelType >= 0 && labelType < Intsec.INTSEC_LT_NUM);
		labelPixmapId = pic.getLabelPixmapId(labelType, error, dragPrev);
		if (labelPixmapId != _labelPixmapId) {
			class setLabelPixmapTask implements Task {
				protected IntsecLabel target;
				protected IntsecCommon pic;
				protected int labelPixmapId;
				protected int prevLabelPixmapId;
				protected Icon prevIcon;
				protected setLabelPixmapTask(IntsecLabel target, IntsecCommon pic, int labelPixmapId) {
					this.target = target;
					this.pic = pic;
					this.labelPixmapId = labelPixmapId;
				}
				public void redo() {
					this.prevLabelPixmapId = this.target._labelPixmapId;
					this.target._labelPixmapId = this.labelPixmapId;
					this.prevIcon = this.target.getIcon();
					this.target.setIcon(this.pic.getLabelPixmap(this.target._labelPixmapId));
				}

				public void undo() {
					this.target.setIcon(this.prevIcon);
					this.target._labelPixmapId = this.prevLabelPixmapId;
				}
			}
			Task task = new setLabelPixmapTask(this, pic, labelPixmapId);
			task.redo();
			OperationManager.getInstance().addTask(task);
		}
	}

	public void mouseDragged(MouseEvent event) {
		mouseMoveEvent(event);
		dispatchToParent(event);
	}
	public void mouseMoved(MouseEvent event) {
		mouseMoveEvent(event);
		dispatchToParent(event);
	}

	/**
	 * Handles mouse move event
	 * @param event
	 */
	private void mouseMoveEvent(MouseEvent event){
		// Shows status and moves mouse cursor.
		MapEdit.app.getMapFrame().showStatus(getX() + event.getX(), getY() + event.getY(), _intsecId);
	    MapEdit.app.getMapFrame().mouseMove(getX() + event.getX(), getY() + event.getY());
	}

	public void mouseClicked(MouseEvent event) {
		dispatchToParent(event);
	}

	public void mouseEntered(MouseEvent event) {
		dispatchToParent(event);
	}

	public void mouseExited(MouseEvent event) {
		dispatchToParent(event);
	}

	public void mousePressed(MouseEvent event) {
		dispatchToParent(event);
	}

	public void mouseReleased(MouseEvent event) {
		dispatchToParent(event);
	}

	private void dispatchToParent(MouseEvent event){
		Component source=(Component)event.getSource();
		if(source == this){
			event.translatePoint(getX(), getY());
		}
		source.getParent().dispatchEvent(event);
	}

  @Override
  public int hashCode() {
    final int prime = 31;
    int result = 1;
    result = prime * result + _intsecId;
    result = prime * result + _labelPixmapId;
    return result;
  }

  @Override
  public boolean equals(Object obj) {
    if (this == obj) return true;
    if (obj == null) return false;
    if (getClass() != obj.getClass()) return false;
    IntsecLabel other = (IntsecLabel) obj;
    if (_intsecId != other._intsecId) return false;
    if (_labelPixmapId != other._labelPixmapId) return false;
    return true;
  }
}

