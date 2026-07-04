package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.BorderLayout;
import java.awt.GridLayout;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;
import java.util.Iterator;

import javax.swing.BorderFactory;
import javax.swing.Box;
import javax.swing.BoxLayout;
import javax.swing.JButton;
import javax.swing.JComboBox;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JOptionPane;
import javax.swing.JPanel;
import javax.swing.JSpinner;
import javax.swing.SpinnerNumberModel;

@SuppressWarnings("serial")
public class IntsecDialog extends Dialog implements ActionListener{
	private static final String TITLE = "Edit intersection";
	
	Intsec _pIntsec; // Intersection
	int _intsecId; // Intersection ID
	boolean _center; // Centered or not
	boolean _delete; // Deleted or not
	IntsecShape _shape = null;
	
	private JButton _okButton;
	private JButton _cancelButton;
	private JButton _deleteButton;
	private JButton _centerButton;
	private JButton _verifycenterButton;
	private JButton _editShapeButton;
	private JSpinner _spinBoxId;
	private JSpinner _spinBoxX;
	private JSpinner _spinBoxY;
	private JSpinner _spinBoxZ;
	private JComboBox<Integer> _comboFirstIntsec;
	
	public IntsecDialog(JFrame parent) {
		super(parent, TITLE);
		
		JPanel mainPanel = new JPanel(new BorderLayout());
		mainPanel.setBorder(BorderFactory.createEmptyBorder(20, 20, 20, 20));

		_spinBoxId = new JSpinner(new SpinnerNumberModel(0, 0, 999999, 1));
		_spinBoxX = new JSpinner(new SpinnerNumberModel(0, -1000000000, 1000000000, 1));
		_spinBoxY = new JSpinner(new SpinnerNumberModel(0, -1000000000, 1000000000, 1));
		_spinBoxZ = new JSpinner(new SpinnerNumberModel(0, -1000000000, 1000000000, 1));
		_comboFirstIntsec = new JComboBox<Integer>();
		_centerButton = new JButton("Centering");
		_centerButton.addActionListener(this);
		JPanel parameterPanel = new JPanel(new GridLayout(6, 2, 0, 10));
		parameterPanel.add(new JLabel("Intersection ID:"));
		parameterPanel.add(_spinBoxId);
		parameterPanel.add(new JLabel("X(m):"));
		parameterPanel.add(_spinBoxX);
		parameterPanel.add(new JLabel("Y(m):"));
		parameterPanel.add(_spinBoxY);
		parameterPanel.add(new JLabel("Z(m):"));
		parameterPanel.add(_spinBoxZ);
		parameterPanel.add(new JLabel(""));
		parameterPanel.add(_centerButton);
		parameterPanel.add(new JLabel("<html>Intersection ID<br />(of Border ID:0)</html>"));
		parameterPanel.add(_comboFirstIntsec);
		mainPanel.add(parameterPanel, BorderLayout.CENTER);
		
		_deleteButton = new JButton("Delete");
		_deleteButton.addActionListener(this);
		_verifycenterButton = new JButton("Confirm");
		_verifycenterButton.addActionListener(this);
		_editShapeButton = new JButton("edit shape");
		_editShapeButton.addActionListener(this);
		_cancelButton = new JButton("Cancel");
		_cancelButton.addActionListener(this);
		_okButton = new JButton("OK");
		_okButton.addActionListener(this);
		JPanel buttonsPanel = new JPanel();
		buttonsPanel.setBorder(BorderFactory.createEmptyBorder(0, 20, 0, 0));
		buttonsPanel.setLayout(new BoxLayout(buttonsPanel, BoxLayout.Y_AXIS));
		buttonsPanel.add(_deleteButton);
		buttonsPanel.add(Box.createVerticalStrut(10));
		buttonsPanel.add(_verifycenterButton);
		buttonsPanel.add(Box.createVerticalStrut(10));
		buttonsPanel.add(_editShapeButton);
		buttonsPanel.add(Box.createVerticalGlue());
		buttonsPanel.add(_cancelButton);
		buttonsPanel.add(Box.createVerticalStrut(10));
		buttonsPanel.add(_okButton);
		mainPanel.add(buttonsPanel, BorderLayout.EAST);

		getContentPane().add(mainPanel, BorderLayout.CENTER);
		setDefaultCloseOperation(DISPOSE_ON_CLOSE);
		pack();
		setResizable(false);
		setLocationRelativeTo(parent);
	}
	
	/***
	 * Initializes this dialog
	 * @param pIntsec
	 */
	public void init(Intsec pIntsec) {
		RefObject<Iterator<Double>> iami = new RefObject<Iterator<Double>>(null);
		Road pRoad;
		int index;
		RefObject<Integer> intsecIdCon = new RefObject<Integer>(0);

		_pIntsec = pIntsec;
		_intsecId = pIntsec.getIntsecId();
		_center = _delete = false;
		_spinBoxId.setValue(_intsecId);
		_spinBoxX.setValue((int)_pIntsec.getMapPosX());
		_spinBoxY.setValue((int)_pIntsec.getMapPosY());
		_spinBoxZ.setValue((int)_pIntsec.getMapPosZ());

		// Right align can not be set...
		index = 0;
		pRoad = _pIntsec.nextRoadByAngle(iami, true, intsecIdCon);
		while (pRoad != null) {
			_comboFirstIntsec.addItem(intsecIdCon.value);
			if (_pIntsec.getFirstIntsecIdCon() == intsecIdCon.value)
				_comboFirstIntsec.setSelectedIndex(index);
			pRoad = _pIntsec.nextRoadByAngle(iami, false, intsecIdCon);
			index++;
		}
	}
	
	/**
	 * Returns whether to be centered or not
	 * @return
	 */
	public boolean isCenter() {
		return _center;
	}
	
	/**
	 * Returns whether to be deleted or not
	 * @return
	 */
	public boolean isDelete() {
		return _delete;
	}
	
	/**
	 * Gets intersection id
	 * @return
	 */
	public int getIntsecId() {
		return _intsecId;
	}
	
	/**
	 * Gets IntsecShape
	 * @return
	 */
	public IntsecShape getIntsecShape() {
		return _shape;
	}
	
	/**
	 * Gets a coordinate of intersection
	 * @return
	 */
	public double[] getCoordinate() {
		double x = (Integer)_spinBoxX.getValue();
		double y = (Integer)_spinBoxY.getValue();
		double z = (Integer)_spinBoxZ.getValue();
		double[] v =  {x, y, z};
		return v;
	}
	
	/**
	 * Gets a first connected intersection id
	 * @return
	 */
	public int FirstIntsecIdCon() {
		int index = _comboFirstIntsec.getSelectedIndex();
		return (index != -1) ? (Integer)_comboFirstIntsec.getSelectedItem() : -1;
	}
	
	/**
	 * Centering button
	 */
	private void on_buttonCenter_clicked() {
		int intsecIdSave;

		if (JOptionPane.showConfirmDialog(this, "Set this intersection to (0, 0, 0)?", TITLE, JOptionPane.YES_NO_OPTION) == JOptionPane.YES_OPTION){
			intsecIdSave = _intsecId;
			getViewData();
			if (_intsecId != _pIntsec.getIntsecId() && MapEdit.app.getMap().getIntsec(_intsecId) != null) {
				JOptionPane.showMessageDialog(this, "This ID is already used by existing intersection.", TITLE, JOptionPane.WARNING_MESSAGE);
				_intsecId = intsecIdSave;
				return;
			}
			_center = true;
			done(Dialog.DialogCode.Accepted);
		}
	};
	
	/**
	 * Deleting button
	 */
	private void on_buttonDelete_clicked() {
		if (JOptionPane.showConfirmDialog(this, "Delete this intersection?", TITLE, JOptionPane.YES_NO_OPTION) == JOptionPane.YES_OPTION){
			_delete = true;
			done(Dialog.DialogCode.Accepted);
		}
	};
	
	/**
	 * Verifying button
	 */
	private void on_buttonVerify_clicked() {
	    Intsec intsecSave = new Intsec(_pIntsec.getIntsecId());
	    RefObject<String> message = new RefObject<String>("");

	    intsecSave.copyMapPos(_pIntsec);
	    intsecSave.setFirstIntsecIdCon(_pIntsec.getFirstIntsecIdCon());
	    getViewData(false);
	    if (!_pIntsec.checkError())
	    	JOptionPane.showMessageDialog(this, "This intersection is valid.", TITLE, JOptionPane.INFORMATION_MESSAGE);
	    else
	    {
	        _pIntsec.getErrorMessage(message);
	        JOptionPane.showMessageDialog(this, message.value, TITLE, JOptionPane.WARNING_MESSAGE);
	    }
	    _pIntsec.copyMapPos(intsecSave);
	    _pIntsec.setFirstIntsecIdCon(intsecSave.getFirstIntsecIdCon());
	}
	/**
	 * Edit shape button
	 */
	private void on_buttonEditShape_clicked() {
		IntsecShapeDialog dialog = new IntsecShapeDialog(null);
		
		int intsecId = _pIntsec.getIntsecId();
		if(_shape != null) {
			dialog.init(_shape, intsecId);
		} else if (_pIntsec.getIntsecShape() != null) {
			dialog.init(new IntsecShape(_pIntsec.getIntsecShape()), intsecId);
		} else {
			dialog.init(_pIntsec.makeIntsecShape(), intsecId);
		}
		
		if (dialog.exec() == Dialog.DialogCode.Accepted) {
			_shape = dialog.getIntsecShape();
		}
	}
	
	/**
	 * OK button
	 */
	private void on_buttonOk_clicked() {
		int intsecIdSave;

		intsecIdSave = _intsecId;

		// _pIntsec's properties have to be changed by caller-side with x, y ,z, FirstIntsec, _intsecId.
		try {
			_spinBoxId.commitEdit();
			_spinBoxX.commitEdit();
			_spinBoxY.commitEdit();
			_spinBoxZ.commitEdit();
			_intsecId = (Integer) _spinBoxId.getValue();
		} catch (java.text.ParseException e) {
			return;
		}

		if (_intsecId != _pIntsec.getIntsecId() && MapEdit.app.getMap().getIntsec(_intsecId) != null) {
			JOptionPane.showMessageDialog(this, "This ID is already used by existing intersection.", TITLE,
			        JOptionPane.WARNING_MESSAGE);
			_intsecId = intsecIdSave;
			return;
		}

		done(Dialog.DialogCode.Accepted);
	}
	
	/**
	 * Cancel button
	 */
	private void on_buttonCancel_clicked() {
		done(Dialog.DialogCode.Rejected);
	}
	
	/**
	 * Gets data from GUI and sets them to intersection object
	 */
	private void getViewData() {
		getViewData(true);
	}

	private void getViewData(boolean getIntsecId) {
		try {
			_spinBoxId.commitEdit();
			_spinBoxX.commitEdit();
			_spinBoxY.commitEdit();
			_spinBoxZ.commitEdit();
	    } catch ( java.text.ParseException e ) {
	    	return;
	    }
		
		if (getIntsecId)
			_intsecId = (Integer)_spinBoxId.getValue();
		_pIntsec.setMapPos((Integer)_spinBoxX.getValue(), (Integer)_spinBoxY.getValue(), (Integer)_spinBoxZ.getValue());
		int index = _comboFirstIntsec.getSelectedIndex();
		if (index != -1)
			_pIntsec.setFirstIntsecIdCon((Integer)_comboFirstIntsec.getSelectedItem());
	};
	
	
	@Override
	public void actionPerformed(ActionEvent event) {
		if(event.getSource() == _okButton){
			on_buttonOk_clicked();
		}else if(event.getSource() == _cancelButton){
			on_buttonCancel_clicked();
		}else if(event.getSource() == _centerButton){
			on_buttonCenter_clicked();
		}else if(event.getSource() == _deleteButton){
			on_buttonDelete_clicked();
		}else if(event.getSource() == _verifycenterButton){
			on_buttonVerify_clicked();
		}else if(event.getSource() == _editShapeButton){
			on_buttonEditShape_clicked();
		}
	}
}
