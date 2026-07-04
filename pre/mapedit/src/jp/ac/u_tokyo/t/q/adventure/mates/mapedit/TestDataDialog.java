package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.BorderLayout;
import java.awt.Dimension;
import java.awt.FlowLayout;
import java.awt.GridLayout;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;
import java.util.Random;

import javax.swing.BorderFactory;
import javax.swing.JButton;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JPanel;
import javax.swing.JSpinner;
import javax.swing.SpinnerNumberModel;

@SuppressWarnings("serial")
public class TestDataDialog extends Dialog implements ActionListener{
	private static final String TITLE = "Test data";
	
	class CenteredLabel extends JLabel {
		public CenteredLabel(String text){
			super(text);
			setHorizontalAlignment(JLabel.CENTER);
		}
	}
	
	class CustomSpinner extends JSpinner {
		public CustomSpinner(){
			super(new SpinnerNumberModel(0, 0, 999999, 1));
			setMaximumSize(new Dimension(10, 10));
		}
		public CustomSpinner(SpinnerNumberModel model){
			super(model);
		}
	}
	
	private JButton _okButton;
	private JButton _cancelButton;
	
	private JSpinner _spinBoxMaxX;
	private JSpinner _spinBoxMaxY;
	private JSpinner _dbSpinDistX;
	private JSpinner _dbSpinDistY;
	private JSpinner _spinBoxCycle4X;
	private JSpinner _spinBoxCycle4Y;
	private JSpinner _spinBoxCycle8X;
	private JSpinner _spinBoxCycle8Y;
	private JSpinner _spinBoxCycleBrX;
	private JSpinner _spinBoxCycleBrY;
	private JSpinner _spinBoxRnd;

	public TestDataDialog(JFrame parent) {
		super(parent, TITLE);
		
		JPanel mainPanel = new JPanel(new BorderLayout());
		mainPanel.setBorder(BorderFactory.createEmptyBorder(20, 20, 20, 20));
		
		_spinBoxMaxX = new CustomSpinner();
		_spinBoxMaxY = new CustomSpinner();
		_dbSpinDistX = new CustomSpinner(new SpinnerNumberModel(0.0, -1e+09, 1e+09, 10.0));
		_dbSpinDistY = new CustomSpinner(new SpinnerNumberModel(0.0, -1e+09, 1e+09, 10.0));
		_spinBoxCycle4X = new CustomSpinner();
		_spinBoxCycle4Y = new CustomSpinner();
		_spinBoxCycle8X = new CustomSpinner();
		_spinBoxCycle8Y = new CustomSpinner();
		_spinBoxCycleBrX = new CustomSpinner();
		_spinBoxCycleBrY = new CustomSpinner();
		_spinBoxRnd = new CustomSpinner();
		
		JPanel panel = new JPanel(new GridLayout(6, 4, 10, 10));
		panel.add(new JLabel("Intersections:"));
		panel.add(_spinBoxMaxX);
		panel.add(new CenteredLabel("x"));
		panel.add(_spinBoxMaxY);
		
		panel.add(new JLabel("Section length(m):"));
		panel.add(_dbSpinDistX);
		panel.add(new CenteredLabel("x"));
		panel.add(_dbSpinDistY);

		panel.add(new JLabel("Section interval (2 lanes each way):"));
		panel.add(_spinBoxCycle4X);
		panel.add(new CenteredLabel("x"));
		panel.add(_spinBoxCycle4Y);
		
		panel.add(new JLabel("Section interval (4 lanes each way):"));
		panel.add(_spinBoxCycle8X);
		panel.add(new CenteredLabel("x"));
		panel.add(_spinBoxCycle8Y);
		
		panel.add(new JLabel("Section interval (branch):"));
		panel.add(_spinBoxCycleBrX);
		panel.add(new CenteredLabel("x"));
		panel.add(_spinBoxCycleBrY);
		
		panel.add(new JLabel("Fluctuation(m):"));
		panel.add(_spinBoxRnd);
		mainPanel.add(panel, BorderLayout.CENTER);

		_okButton = new JButton("OK");
		_okButton.addActionListener(this);
		_cancelButton = new JButton("Cancel");
		_cancelButton.addActionListener(this);
		JPanel buttonPanel = new JPanel(new FlowLayout(FlowLayout.RIGHT));
		buttonPanel.add(_cancelButton);
		buttonPanel.add(_okButton);
		mainPanel.add(buttonPanel, BorderLayout.SOUTH);
		
		getContentPane().add(mainPanel, BorderLayout.CENTER);
		
		setDefaultCloseOperation(DISPOSE_ON_CLOSE);
		pack();
		
		setLocationRelativeTo(parent);
	}
	
	/**
	 * Initializing
	 */
	public void init() {
	    _spinBoxMaxX.setValue(10);
	    _spinBoxMaxY.setValue(10);
	    _dbSpinDistX.setValue(100.0);
	    _dbSpinDistY.setValue(100.0);
	    _spinBoxCycle4X.setValue(3);
	    _spinBoxCycle4Y.setValue(3);
	    _spinBoxCycle8X.setValue(6);
	    _spinBoxCycle8Y.setValue(6);
	    _spinBoxCycleBrX.setValue(2);
	    _spinBoxCycleBrY.setValue(2);
	}
	
	/**
	 * OK button
	 */
	private void on_buttonOk_clicked() {
		Intsec    pIntsec;
	    Road      pRoad;
	    int       intsecId, x, y, maxX, maxY;
	    int       cycle4X, cycle4Y, cycle8X, cycle8Y, cycleBrX, cycleBrY, rnd, rndX, rndY;
	    RefObject<Boolean>      bAlready = new RefObject<Boolean>(false);
	    double    distX, distY, initX, initY;
	    Random rand;
	    
	    try {
	    	_spinBoxMaxX.commitEdit();
	    	_spinBoxMaxX.commitEdit();
	    	_spinBoxMaxY.commitEdit();
	    	_dbSpinDistX.commitEdit();
	    	_dbSpinDistY.commitEdit();
	    	_spinBoxCycle4X.commitEdit();
	    	_spinBoxCycle4Y.commitEdit();
	    	_spinBoxCycle8X.commitEdit();
	    	_spinBoxCycle8Y.commitEdit();
	    	_spinBoxCycleBrX.commitEdit();
	    	_spinBoxCycleBrY.commitEdit();
	    	_spinBoxRnd.commitEdit();
	    } catch ( java.text.ParseException e ) { 
	    	return;
	    }

	    MapEdit.app.getMap().deleteAll();
	    MapEdit.app.setDefault();
	    maxX = (Integer)_spinBoxMaxX.getValue();
	    maxY = (Integer)_spinBoxMaxY.getValue();
	    distX = (Double)_dbSpinDistX.getValue();
	    distY = (Double)_dbSpinDistY.getValue();
	    cycle4X = (Integer)_spinBoxCycle4X.getValue();
	    cycle4Y = (Integer)_spinBoxCycle4Y.getValue();
	    cycle8X = (Integer)_spinBoxCycle8X.getValue();
	    cycle8Y = (Integer)_spinBoxCycle8Y.getValue();
	    cycleBrX = (Integer)_spinBoxCycleBrX.getValue();
	    cycleBrY = (Integer)_spinBoxCycleBrY.getValue();
	    rnd = (Integer)_spinBoxRnd.getValue();
	    rndX = rndY = 0;
	    rand = new Random(System.currentTimeMillis());
	    initX = -distX * maxX / 2;
	    initY = -distY * maxY / 2;
	    MapEdit.app.setViewMagni(1.0);
	    MapEdit.app.setViewMap(initX - distX, initY - distY);
	    for (intsecId = 0; intsecId < maxX * maxY; intsecId++)
	    {
	        pIntsec = MapEdit.app.getMap().createIntsec(intsecId);
	        if (rnd != 0) {
	            rndX = rand.nextInt() % (rnd * 2 + 1) - rnd;
	            rndY = rand.nextInt() % (rnd * 2 + 1) - rnd;
	            //qDebug("%d %d", rndX, rndY);
	        }
	        pIntsec.setMapPos((intsecId % maxX) * distX + initX + rndX,
	                           (intsecId / maxX) * distY + initY + rndY, 0);
	    }
	    for (x = 0; x < maxX - 1; x++)
	    {
	        for (y = 1; y < maxY - 1; y++)
	        {
	            pRoad = MapEdit.app.getMap().createRoad(MapEdit.app.getMap().getIntsec(x + y * maxX),
	                                               MapEdit.app.getMap().getIntsec(x + 1 + y * maxX),
	                                               bAlready);
	            if      (y % cycle8Y == 0)
	            {
	                pRoad.setLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_OUT, 4);
	                pRoad.setLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_IN,  4);
	                pRoad.setLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_OUT, 4);
	                pRoad.setLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_IN,  4);
	            }
	            else if (y % cycle4Y == 0)
	                pRoad.setLane4();
	        }
	    }
	    for (x = 1; x < maxX - 1; x++)
	    {
	        for (y = 0; y < maxY - 1; y++)
	        {
	            pRoad = MapEdit.app.getMap().createRoad(MapEdit.app.getMap().getIntsec(x + y * maxX),
	                                               MapEdit.app.getMap().getIntsec(x + ( y + 1 ) * maxX), bAlready);
	            if      (x % cycle8X == 0)
	            {
	                pRoad.setLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_OUT, 4);
	                pRoad.setLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_IN,  4);
	                pRoad.setLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_OUT, 4);
	                pRoad.setLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_IN,  4);
	            }
	            else if (x % cycle4X == 0)
	                pRoad.setLane4();
	        }
	    }
	    MapEdit.app.getMap().deleteIntsec(0);
	    MapEdit.app.getMap().deleteIntsec(maxX - 1);
	    MapEdit.app.getMap().deleteIntsec(maxX * (maxY - 1));
	    MapEdit.app.getMap().deleteIntsec(maxX * maxY - 1);
	    intsecId = maxX * maxY;
	    for (x = 1; x < maxX - 2; x += cycleBrX)
	    {
	        for (y = 1; y < maxY - 2; y += cycleBrY)
	        {
	            pIntsec = MapEdit.app.getMap().createIntsec(intsecId);
	            pIntsec.setMapPos(x * distX + distX / 2 + initX,
	                                y * distY +           + initY, 0);
	            MapEdit.app.getMap().replaceRoad(MapEdit.app.getMap().getIntsec(x + y * maxX),
	                                        MapEdit.app.getMap().getIntsec(intsecId),
	                                        MapEdit.app.getMap().getIntsec(x + 1 + y * maxX));
	            pRoad = MapEdit.app.getMap().createRoad(MapEdit.app.getMap().getIntsec(intsecId),
	                                               MapEdit.app.getMap().getIntsec(x + y * maxX), bAlready);
	            if      (y % cycle8Y == 0)
	            {
	                pRoad.setLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_OUT, 4);
	                pRoad.setLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_IN,  4);
	                pRoad.setLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_OUT, 4);
	                pRoad.setLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_IN,  4);
	            }
	            else if (y % cycle4Y == 0)
	                pRoad.setLane4();
	            intsecId++;
	            pIntsec = MapEdit.app.getMap().createIntsec(intsecId);
	            pIntsec.setMapPos(x * distX + distX / 2 + initX,
	                                y * distY + distY / 2 + initY, 0);
	            MapEdit.app.getMap().createRoad(MapEdit.app.getMap().getIntsec(intsecId - 1),
	                                       MapEdit.app.getMap().getIntsec(intsecId), bAlready);
	            intsecId++;
	        }
	    }
	    MapEdit.app.getMapFrame().repaintAll(true, true);
	    
		done(Dialog.DialogCode.Accepted);
	}
	
	/**
	 * Cancel button
	 */
	private void on_buttonCancel_clicked() {
		done(Dialog.DialogCode.Rejected);
	};
	
	public void actionPerformed(ActionEvent event) {
		if(event.getSource() == _okButton){
			on_buttonOk_clicked();
		}else if(event.getSource() == _cancelButton){
			on_buttonCancel_clicked();
		}
	}
	
	public static void main(String[] args) {
		TestDataDialog dialog = new TestDataDialog(null);
		dialog.init();		
		dialog.setLocationRelativeTo(null);
		dialog.setVisible(true);
	}
}
