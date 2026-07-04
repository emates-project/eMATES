package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.BorderLayout;
import java.awt.Dimension;
import java.awt.GridLayout;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;

import javax.swing.BorderFactory;
import javax.swing.Box;
import javax.swing.BoxLayout;
import javax.swing.ImageIcon;
import javax.swing.JButton;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JPanel;
import javax.swing.border.EmptyBorder;

public class IntsecShapeDialog extends Dialog implements ActionListener {
	private static final String TITLE = "Edit intersection shape";

	private IntsecShapeFrame _intsecShapeFrame;

	private JButton _resetButton;
	private JButton _undoButton;
	private JButton _redoButton;
	private JButton _directInputButton;

	private JButton _applyButton;
	private JButton _cancelButton;

	private JLabel _statusBar;

	private IntsecShape _intsecShapeBackup = null; // to reset edited shape
	private SubOperationManager _operationManager = new SubOperationManager();
	private static final ImageIcon APP_ICON = new ImageIcon("icon/map_editor.png");

	public IntsecShapeDialog(JFrame parent) {
		super(parent, TITLE);
		setDefaultCloseOperation(DISPOSE_ON_CLOSE);
		setIconImage(APP_ICON.getImage());

		_intsecShapeFrame = new IntsecShapeFrame(this, new BorderLayout());
		_intsecShapeFrame.setBorder(BorderFactory.createEmptyBorder(20, 20, 20, 20));
		_intsecShapeFrame.setPreferredSize(new Dimension(800, 600));
		add(_intsecShapeFrame, BorderLayout.CENTER);

		// Create button area
		JPanel buttonsPanel = new JPanel();
		buttonsPanel.setLayout(new BoxLayout(buttonsPanel, BoxLayout.Y_AXIS));
		buttonsPanel.setBorder(new EmptyBorder(5, 5, 5, 5));
		_resetButton = new JButton("reset");
		_undoButton = new JButton("undo");
		_redoButton = new JButton("redo");
		_directInputButton = new JButton("direct input");
		_applyButton = new JButton("apply");
		_cancelButton = new JButton("cancel");
		JButton[] buttons = {_resetButton, _undoButton, _redoButton, _directInputButton, _applyButton, _cancelButton};
		for (JButton button : buttons) {
			button.setMaximumSize(new Dimension(Short.MAX_VALUE, button.getMaximumSize().height));
			button.addActionListener(this);
		}
		buttonsPanel.add(_resetButton);
		buttonsPanel.add(Box.createVerticalStrut(10));
		buttonsPanel.add(_undoButton);
		buttonsPanel.add(Box.createVerticalStrut(10));
		buttonsPanel.add(_redoButton);
		buttonsPanel.add(Box.createVerticalStrut(10));
		buttonsPanel.add(_directInputButton);
		buttonsPanel.add(Box.createGlue());
		buttonsPanel.add(_applyButton);
		buttonsPanel.add(Box.createVerticalStrut(10));
		buttonsPanel.add(_cancelButton);
		add(buttonsPanel, BorderLayout.EAST);

		// Create Status bar
		JPanel bar = new JPanel(new GridLayout(1,1));
		_statusBar = new JLabel("");
		_statusBar.setBorder(new EmptyBorder(0,5,0,0));
		_statusBar.setPreferredSize(new Dimension(100, 20));
		bar.add(_statusBar);
		add(bar, BorderLayout.SOUTH);

		pack();
		setLocationRelativeTo(parent);

		getRootPane().setDefaultButton(_applyButton);
		_applyButton.requestFocus();
	}

	public void init(IntsecShape intsecShape, int intsecId) {
		setTitle(TITLE + String.format(" : ID=%d", intsecId));
		_intsecShapeBackup = new IntsecShape(intsecShape);
		_intsecShapeFrame.init(intsecShape);
		_intsecShapeFrame.fit();
	}

	public IntsecShape getIntsecShape() {
		return _intsecShapeFrame.getIntsecShape();
	}

	public void setStatus(String text) {
		_statusBar.setText(text);
	}

	SubOperationManager getOperationManager() {
		return _operationManager;
	}

	private void on_buttonReset_clicked() {
		_operationManager.startOperation("Intersection.Reset");
		class ResetIntsecShapeTask implements Task {
			protected IntsecShapeFrame intsecShapeFrame;
			protected IntsecShape oldIntsecShape;
			protected IntsecShape newIntsecShape;

			ResetIntsecShapeTask (IntsecShapeFrame intsecShapeFrame, IntsecShape intsecShape) {
				this.intsecShapeFrame = intsecShapeFrame;
				this.oldIntsecShape = intsecShapeFrame.getIntsecShape();
				this.newIntsecShape = new IntsecShape(intsecShape);
			}
			@Override
			public void redo() {
				this.intsecShapeFrame.init(this.newIntsecShape);
				this.intsecShapeFrame.repaint();
			}
			@Override
			public void undo() {
				this.intsecShapeFrame.init(this.oldIntsecShape);
				this.intsecShapeFrame.repaint();
			}

		}

		Task resetIntsecShapeTask = new ResetIntsecShapeTask(_intsecShapeFrame, _intsecShapeBackup);
		resetIntsecShapeTask.redo();
		_operationManager.addTask(resetIntsecShapeTask);
		_operationManager.finishOperation();
	}
	private void on_buttonUndo_clicked() {
		_operationManager.undo();
	}
	private void on_buttonRedo_clicked() {
		/* TODO implement */
		_operationManager.redo();
	}
	private void on_buttonDirectInput_clicked() {
		int cornerId = _intsecShapeFrame.getSelectedCornerId();
		if(cornerId < 0) {
			return;
		}

		double[] coord = _intsecShapeFrame.getVertexCoordinate(cornerId);
		if(coord==null) {
			return;
		}

		Coord2DInputDialog dialog = new Coord2DInputDialog(null, "direct input", coord[0], coord[1]);
		double[] result = dialog. exec();
		if(result==null) {
			// canceled
			return;
		}

		_operationManager.startOperation("Intersection.Delete");

		class SetVertexCoordinateTask implements Task {
			protected IntsecShapeFrame intsecShapeFrame;
			protected int cornerId;
			protected double oldX;
			protected double oldY;
			protected double oldZ;
			protected double newX;
			protected double newY;
			protected double newZ;
			SetVertexCoordinateTask (IntsecShapeFrame intsecShapeFrame, int cornerId, double oldX, double oldY, double oldZ, double newX, double newY, double newZ) {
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
				this.intsecShapeFrame.setVertexCoordinate(this.cornerId, this.oldX, this.oldY, this.oldZ);
				this.intsecShapeFrame.repaint();
			}
		};
		Task setVertexCoordinateTask = new SetVertexCoordinateTask(_intsecShapeFrame, cornerId, coord[0], coord[1], coord[2], result[0], result[1], coord[2]);
		setVertexCoordinateTask.redo();
		_operationManager.addTask(setVertexCoordinateTask);

		_operationManager.finishOperation();
	}
	private void on_buttonApply_clicked() {
		/* TODO implement */
		done(Dialog.DialogCode.Accepted);
	}
	private void on_buttonCancel_clicked() {
		/* TODO implement */
		done(Dialog.DialogCode.Rejected);
	}

	@Override
	public void actionPerformed(ActionEvent event) {
		if(event.getSource() == _applyButton){
			on_buttonApply_clicked();
		}else if(event.getSource() == _cancelButton){
			on_buttonCancel_clicked();
		}else if(event.getSource() == _resetButton){
			on_buttonReset_clicked();
		}else if(event.getSource() == _undoButton){
			on_buttonUndo_clicked();
		}else if(event.getSource() == _redoButton){
			on_buttonRedo_clicked();
		}else if(event.getSource() == _directInputButton){
			on_buttonDirectInput_clicked();
		}
	}

	public static void main(String[] args) {
		Intsec intsec1 = new Intsec(0);
		intsec1.setMapPos(0, 0, 0);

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
