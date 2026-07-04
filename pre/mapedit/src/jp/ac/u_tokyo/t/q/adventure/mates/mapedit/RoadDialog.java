package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.BorderLayout;
import java.awt.Dimension;
import java.awt.FlowLayout;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;

import javax.swing.BorderFactory;
import javax.swing.Box;
import javax.swing.BoxLayout;
import javax.swing.ButtonGroup;
import javax.swing.ImageIcon;
import javax.swing.JButton;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JOptionPane;
import javax.swing.JPanel;
import javax.swing.JRadioButton;
import javax.swing.JSpinner;
import javax.swing.SpinnerNumberModel;
import javax.swing.SwingConstants;
import javax.swing.border.Border;

@SuppressWarnings("serial")
public class RoadDialog extends Dialog implements ActionListener{
	private static final String TITLE = "Edit Section";
	private enum laneNumType {
		lane2, lane4, laneOther
	}
	
	Road _pRoad; // Road object
	int _roadIntsecType1, _roadIntsecType2; // Road type (up and bottom)
	boolean _delete; // Flag for deleting road
	boolean _delIntsec; // Flag for deleting road and its intersections
	
	private JButton _okButton;
	private JButton _cancelButton;
	
	private JButton _deleteButton;
	private JButton _delIntsecButton;
	private JButton _verifycenterButton;

    private JSpinner _spinBoxIn1;
    private JSpinner _spinBoxOut1;
    private JSpinner _spinBoxOut2;
    private JSpinner _spinBoxIn2;
	
    private JRadioButton _radioLane2;
    private JRadioButton _radioLane4;
    private JRadioButton _radioLaneOther;
    
    private JLabel _labelIntsecIcon1;
    private JLabel _labelIntsecId1;
    private JLabel _labelIntsecPos1;
    private JLabel _labelIntsecIcon2;
    private JLabel _labelIntsecId2;
    private JLabel _labelIntsecPos2;
	
	public RoadDialog(JFrame parent) {
		super(parent, TITLE);
		
		JPanel mainPanel = new JPanel(new BorderLayout());
		mainPanel.setBorder(BorderFactory.createEmptyBorder(20, 20, 20, 20));
		
		// Make top panel
		ButtonGroup group = new ButtonGroup();
		_radioLane2 = new JRadioButton("1 lane each way");
		_radioLane2.addActionListener(this);
		_radioLane4 = new JRadioButton("2 lanes each way");
		_radioLane4.addActionListener(this);
		_radioLaneOther = new JRadioButton("Other");
		_radioLaneOther.addActionListener(this);
		group.add(_radioLane2);
		group.add(_radioLane4);
		group.add(_radioLaneOther);
		_verifycenterButton = new JButton("Confirm");
		_verifycenterButton.addActionListener(this);
		JPanel radioButtonsPanel = new JPanel();
		radioButtonsPanel.setBorder(BorderFactory.createEmptyBorder(0, 20, 0, 0));
		radioButtonsPanel.setLayout(new BoxLayout(radioButtonsPanel, BoxLayout.X_AXIS));
		radioButtonsPanel.add(_radioLane2);
		radioButtonsPanel.add(_radioLane4);
		radioButtonsPanel.add(_radioLaneOther);
		radioButtonsPanel.add(Box.createHorizontalGlue());
		radioButtonsPanel.add(Box.createHorizontalStrut(30));
		radioButtonsPanel.add(_verifycenterButton);
		mainPanel.add(radioButtonsPanel, BorderLayout.NORTH);
		
		Border border = BorderFactory.createLoweredBevelBorder();
		
		// Make center panel
		_labelIntsecIcon1 = new JLabel(new ImageIcon("icon/intsec_normal.png"));
		_labelIntsecId1 = new JLabel("0", SwingConstants.RIGHT);
		_labelIntsecId1.setPreferredSize(new Dimension(100, 20));
		_labelIntsecId1.setBorder(border);
		_labelIntsecPos1 = new JLabel("(0, 0)", SwingConstants.RIGHT);
		_labelIntsecPos1.setPreferredSize(new Dimension(100, 20));
		_labelIntsecPos1.setBorder(border);
		_spinBoxIn1 = new JSpinner(new SpinnerNumberModel(0, 0, 9, 1));
		_spinBoxOut1 = new JSpinner(new SpinnerNumberModel(0, 0, 9, 1));
		JPanel firstIntersecPanel = GetInterscPanel(_labelIntsecIcon1, _labelIntsecId1, _labelIntsecPos1, _spinBoxIn1, _spinBoxOut1);
		_labelIntsecIcon2 = new JLabel(new ImageIcon("icon/intsec_normal.png"));
		_labelIntsecId2 = new JLabel("0", SwingConstants.RIGHT);
		_labelIntsecId2.setPreferredSize(new Dimension(100, 20));
		_labelIntsecId2.setBorder(border);
		_labelIntsecPos2 = new JLabel("(0, 0)", SwingConstants.RIGHT);
		_labelIntsecPos2.setPreferredSize(new Dimension(100, 20));
		_labelIntsecPos2.setBorder(border);
		_spinBoxIn2 = new JSpinner(new SpinnerNumberModel(0, 0, 9, 1));
		_spinBoxOut2 = new JSpinner(new SpinnerNumberModel(0, 0, 9, 1));
		JPanel secondIntersecPanel = GetInterscPanel(_labelIntsecIcon2, _labelIntsecId2, _labelIntsecPos2, _spinBoxIn2, _spinBoxOut2);
		JPanel intersecInfoPanel = new JPanel(new BorderLayout());
		intersecInfoPanel.setBorder(BorderFactory.createEmptyBorder(20, 0, 20, 0));
		intersecInfoPanel.add(firstIntersecPanel, BorderLayout.NORTH);
		intersecInfoPanel.add(new JLabel(new ImageIcon("icon/road_dir.png")), BorderLayout.CENTER);
		intersecInfoPanel.add(secondIntersecPanel, BorderLayout.SOUTH);
		mainPanel.add(intersecInfoPanel, BorderLayout.CENTER);
		
		// Make bottom panel
		_deleteButton = new JButton("Delete section only");
		_deleteButton.addActionListener(this);
		_delIntsecButton = new JButton("Delete section with intersections");
		_delIntsecButton.addActionListener(this);
		JPanel deleteButtonsPanel = new JPanel();
		deleteButtonsPanel.setLayout(new BoxLayout(deleteButtonsPanel, BoxLayout.Y_AXIS));
		deleteButtonsPanel.add(_deleteButton);
		deleteButtonsPanel.add(Box.createVerticalStrut(10));
		deleteButtonsPanel.add(_delIntsecButton);
		_okButton = new JButton("OK");
		_okButton.addActionListener(this);
		_cancelButton = new JButton("Cancel");
		_cancelButton.addActionListener(this);
		JPanel okCancelButtonsPanel = new JPanel();
		okCancelButtonsPanel.setLayout(new BoxLayout(okCancelButtonsPanel, BoxLayout.Y_AXIS));
		okCancelButtonsPanel.add(_cancelButton);
		okCancelButtonsPanel.add(Box.createVerticalStrut(10));
		okCancelButtonsPanel.add(_okButton);
		JPanel buttonsPanel = new JPanel();
		buttonsPanel.setLayout(new BoxLayout(buttonsPanel, BoxLayout.X_AXIS));
		buttonsPanel.add(deleteButtonsPanel);
		buttonsPanel.add(Box.createHorizontalGlue());
		buttonsPanel.add(okCancelButtonsPanel);
		mainPanel.add(buttonsPanel, BorderLayout.SOUTH);
		
		getContentPane().add(mainPanel, BorderLayout.CENTER);
		setDefaultCloseOperation(DISPOSE_ON_CLOSE);
		pack();
		setResizable(false);
		setLocationRelativeTo(parent);
	}

	private static JPanel GetInterscPanel(JLabel labelIntsecIcon, JLabel labelIntsecId, JLabel labelIntsecPos, JSpinner spinBoxIn, JSpinner spinBoxOut){
		JPanel topPanel = new JPanel();
		topPanel.add(labelIntsecIcon);
		topPanel.add(new JLabel("Intersection ID:"));
		topPanel.add(labelIntsecId);
		topPanel.add(Box.createHorizontalStrut(50));
		topPanel.add(new JLabel("Position:"));
		topPanel.add(labelIntsecPos);
		JPanel bottomPanel = new JPanel(new FlowLayout(FlowLayout.RIGHT));
		bottomPanel.add(new JLabel("Outflow lanes from section:"));
		bottomPanel.add(spinBoxIn);
		bottomPanel.add(Box.createHorizontalStrut(10));
		bottomPanel.add(new JLabel("Inflow lanes to section:"));
		bottomPanel.add(spinBoxOut);
		
		JPanel intersecPanel = new JPanel(new BorderLayout());
		intersecPanel.add(topPanel, BorderLayout.NORTH);
		intersecPanel.add(bottomPanel, BorderLayout.SOUTH);
		
		return intersecPanel;
	}
	
	/**
	 * Initializes this dialog
	 * @param pRoad
	 */
	public void init(Road pRoad) {
		Intsec pIntsec1;
		Intsec pIntsec2;
		StringBuilder intsecPos1 = new StringBuilder();
		StringBuilder intsecPos2 = new StringBuilder();

		_pRoad = pRoad;
		if (pRoad.getIntsec(Road.ROAD_IT_SMALL).getMapPosY() > pRoad.getIntsec(Road.ROAD_IT_LARGE).getMapPosY()) {
			_roadIntsecType1 = Road.ROAD_IT_SMALL;
			_roadIntsecType2 = Road.ROAD_IT_LARGE;
		} else if (pRoad.getIntsec(Road.ROAD_IT_SMALL).getMapPosY() < pRoad.getIntsec(Road.ROAD_IT_LARGE).getMapPosY()) {
			_roadIntsecType1 = Road.ROAD_IT_LARGE;
			_roadIntsecType2 = Road.ROAD_IT_SMALL;
		} else {
			if (pRoad.getIntsec(Road.ROAD_IT_SMALL).getMapPosX() < pRoad.getIntsec(Road.ROAD_IT_LARGE).getMapPosX()) {
				_roadIntsecType1 = Road.ROAD_IT_SMALL;
				_roadIntsecType2 = Road.ROAD_IT_LARGE;
			} else {
				_roadIntsecType1 = Road.ROAD_IT_LARGE;
				_roadIntsecType2 = Road.ROAD_IT_SMALL;
			}
		}
		pIntsec1 = pRoad.getIntsec(_roadIntsecType1);
		pIntsec2 = pRoad.getIntsec(_roadIntsecType2);
		
		_labelIntsecIcon1.setIcon(pIntsec1.getPixmapLabel());
		
		_labelIntsecIcon1.setIcon(pIntsec1.getPixmapLabel());
		_labelIntsecIcon2.setIcon(pIntsec2.getPixmapLabel());
		_labelIntsecId1.setText(String.valueOf(pIntsec1.getIntsecId()));
		_labelIntsecId2.setText(String.valueOf(pIntsec2.getIntsecId()));
		intsecPos1.append("(").append(pIntsec1.getMapPosX()).append(", ")
				.append(pIntsec1.getMapPosY()).append(")");
		intsecPos2.append("(").append(pIntsec2.getMapPosX()).append(", ")
				.append(pIntsec2.getMapPosY()).append(")");
		_labelIntsecPos1.setText(intsecPos1.toString());
		_labelIntsecPos2.setText(intsecPos2.toString());
		_spinBoxOut1.setValue(pRoad.getLane(_roadIntsecType1, Road.ROAD_LT_OUT));
		_spinBoxOut2.setValue(pRoad.getLane(_roadIntsecType2, Road.ROAD_LT_OUT));
		_spinBoxIn1.setValue(pRoad.getLane(_roadIntsecType1, Road.ROAD_LT_IN));
		_spinBoxIn2.setValue(pRoad.getLane(_roadIntsecType2, Road.ROAD_LT_IN));
		if (pRoad.isLane2())
			setLaneNumType(laneNumType.lane2);
		else if (pRoad.isLane4())
			setLaneNumType(laneNumType.lane4);
		else
			setLaneNumType(laneNumType.laneOther);
		_delete = false;
		_delIntsec = false;
	}
	
	/**
	 * Gets whether deleting is selected or not
	 * @return
	 */
	public boolean isDelete() {
		return _delete;
	}
	
	/**
	 * Gets whether deleting road and its intersections is selected or not
	 * @return
	 */
	public boolean isDelIntsec() {
		return _delIntsec;
	}
	
	/**
	 * 1 lane for each way radio button
	 */
	private void on_radioLane2_clicked() {
		setLaneNumType(laneNumType.lane2);
	}

	/**
	 * 2 lanes for each way radio button
	 */
	private void on_radioLane4_clicked() {
		setLaneNumType(laneNumType.lane4);
	}
	
	/**
	 * Other lane type radio button
	 */
	private void on_radioLaneOther_clicked() {
		setLaneNumType(laneNumType.laneOther);
	}

	/**
	 * Deleting button
	 */
	private void on_buttonDelete_clicked() {
		if (JOptionPane.showConfirmDialog(this, "Delete this section?", TITLE, JOptionPane.YES_NO_OPTION) == JOptionPane.YES_OPTION){
			_delete = true;
			done(Dialog.DialogCode.Accepted);
		}
	}
	
	/**
	 * Delete road and intersection button
	 */
	private void on_buttonDelIntsec_clicked() {
		if (JOptionPane.showConfirmDialog(this, "Delete this section and connected intersections?", TITLE, JOptionPane.YES_NO_OPTION) == JOptionPane.YES_OPTION){
			_delIntsec = true;
			done(Dialog.DialogCode.Accepted);
		}
	}
	
	/**
	 * Verification button
	 */
	private  void on_buttonVerify_clicked(){
	    Road roadSave = new Road(_pRoad.getRoadId(), _pRoad.getIntsec(Road.ROAD_IT_SMALL), _pRoad.getIntsec(Road.ROAD_IT_LARGE));
		RefObject<String> message = new RefObject<String>("");
		
		//qDebug("RoadDialog.on_buttonVerify_clicked %s", message.c_str());
		roadSave.copyLane(_pRoad);
		getViewData();
		if (!_pRoad.checkError())
			JOptionPane.showMessageDialog(this, "This section is valid.", TITLE, JOptionPane.INFORMATION_MESSAGE);
		else
		{
			_pRoad.getErrorMessage(message);
			JOptionPane.showMessageDialog(this, message.value, TITLE, JOptionPane.WARNING_MESSAGE);
		}
		_pRoad.copyLane(roadSave);
		//qDebug("RoadDialog.on_buttonVerify_clicked %s", message.c_str());
	}
	
	/**
	 * OK button
	 */
	private void on_buttonOk_clicked() {
		boolean isLaneChanged = (
			_pRoad.getLane(_roadIntsecType1, Road.ROAD_LT_OUT) != (Integer)_spinBoxOut1.getValue() ||
			_pRoad.getLane(_roadIntsecType2, Road.ROAD_LT_OUT) != (Integer)_spinBoxOut2.getValue() ||
			_pRoad.getLane(_roadIntsecType1, Road.ROAD_LT_IN) != (Integer)_spinBoxIn1.getValue() ||
			_pRoad.getLane(_roadIntsecType2, Road.ROAD_LT_IN) != (Integer)_spinBoxIn2.getValue());

		boolean deleteIntsecShapes = false;
		if(isLaneChanged) {
			boolean intsecShapeExists = (
				_pRoad.getIntsec(Road.ROAD_IT_SMALL).getIntsecShape() != null ||
				_pRoad.getIntsec(Road.ROAD_IT_LARGE).getIntsecShape() != null);
			if(intsecShapeExists) {
				int option = JOptionPane.showConfirmDialog(this, "Existing intersection shape will be deleted.\nDo you want to continue?", "MapEditor", JOptionPane.OK_CANCEL_OPTION, JOptionPane.WARNING_MESSAGE);
				if(option == JOptionPane.CANCEL_OPTION) {
					return;
				}
			}
			deleteIntsecShapes = true;
		}
		getViewData(deleteIntsecShapes);
		done(Dialog.DialogCode.Accepted);
	}
	
	/**
	 * Cancel button
	 */
	private void on_buttonCancel_clicked() {
		done(Dialog.DialogCode.Rejected);
	}
	
	/**
	 * Sets lane number type
	 * @param lnt
	 */
	private void setLaneNumType(laneNumType lnt) {
		if (lnt == laneNumType.lane2) {
			_radioLane2.setSelected(true);
			_spinBoxOut1.setValue(1);
			_spinBoxOut2.setValue(1);
			_spinBoxIn1.setValue(1);
			_spinBoxIn2.setValue(1);
		} else if (lnt == laneNumType.lane4) {
			_radioLane4.setSelected(true);
			_spinBoxOut1.setValue(2);
			_spinBoxOut2.setValue(2);
			_spinBoxIn1.setValue(2);
			_spinBoxIn2.setValue(2);
		} else
			_radioLaneOther.setSelected(true);
		_spinBoxOut1.setEnabled(lnt == laneNumType.laneOther);
		_spinBoxOut2.setEnabled(lnt == laneNumType.laneOther);
		_spinBoxIn1.setEnabled(lnt == laneNumType.laneOther);
		_spinBoxIn2.setEnabled(lnt == laneNumType.laneOther);
	}
	
	private void getViewData() {
		getViewData(false);
	}
	
	/**
	 * Gets view data
	 */
	private void getViewData(boolean deleteIntsecShapes) {
		OperationManager.getInstance().startOperation("Road.SetLanes");
		_pRoad.setLane(_roadIntsecType1, Road.ROAD_LT_OUT, (Integer)_spinBoxOut1.getValue());
		_pRoad.setLane(_roadIntsecType2, Road.ROAD_LT_OUT, (Integer)_spinBoxOut2.getValue());
		_pRoad.setLane(_roadIntsecType1, Road.ROAD_LT_IN, (Integer)_spinBoxIn1.getValue());
		_pRoad.setLane(_roadIntsecType2, Road.ROAD_LT_IN, (Integer)_spinBoxIn2.getValue());
		if(deleteIntsecShapes) {
			_pRoad.getIntsec(Road.ROAD_IT_SMALL).deleteIntsecShape();
			_pRoad.getIntsec(Road.ROAD_IT_LARGE).deleteIntsecShape();
		}
		OperationManager.getInstance().finishOperation();
	}
	
	@Override
	public void actionPerformed(ActionEvent event) {
		if(event.getSource() == _okButton){
			on_buttonOk_clicked();
		}else if(event.getSource() == _cancelButton){
			on_buttonCancel_clicked();
		}else if(event.getSource() == _deleteButton){
			on_buttonDelete_clicked();
		}else if(event.getSource() == _delIntsecButton){
			on_buttonDelIntsec_clicked();
		}else if(event.getSource() == _verifycenterButton){
			on_buttonVerify_clicked();
		}else if(event.getSource() == _radioLane2){
			on_radioLane2_clicked();
		}else if(event.getSource() == _radioLane4){
			on_radioLane4_clicked();
		}else if(event.getSource() == _radioLaneOther){
			on_radioLaneOther_clicked();
		}
	}
}
