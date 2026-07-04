package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.BorderLayout;
import java.awt.Dimension;
import java.awt.FlowLayout;
import java.awt.GridBagConstraints;
import java.awt.GridBagLayout;
import java.awt.GridLayout;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;

import javax.swing.BorderFactory;
import javax.swing.Box;
import javax.swing.BoxLayout;
import javax.swing.JButton;
import javax.swing.JCheckBox;
import javax.swing.JComponent;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JOptionPane;
import javax.swing.JPanel;
import javax.swing.JSpinner;
import javax.swing.JTextField;
import javax.swing.SpinnerNumberModel;

@SuppressWarnings("serial")
public class SetupDialog extends Dialog implements ActionListener{
	private static final String TITLE = "Setting";
	
    private JSpinner _dbSpinViewMapX;
    private JSpinner _dbSpinViewMapY;
    private JSpinner _dbSpinViewMagni;
    
	private JCheckBox _checkClearView;
	private JCheckBox _checkShowId;
	
	private JCheckBox _checkBackImage;
    private JTextField _lineEditBackFile;
    private JButton _backFileButton;

    private JSpinner _dbSpinBackMapX;
    private JSpinner _dbSpinBackMapY;
    private JSpinner _dbSpinBackMagni;
	
    private JButton _okButton;
	private JButton _cancelButton;
	
	public SetupDialog(JFrame parent) {
		super(parent, TITLE);
		
		JPanel mainPanel = new JPanel();
		mainPanel.setBorder(BorderFactory.createEmptyBorder(20, 20, 20, 20));
		mainPanel.setLayout(new BoxLayout(mainPanel, BoxLayout.Y_AXIS));
		
		// Makes view settings panel
		_dbSpinViewMapX = new JSpinner(new SpinnerNumberModel(0, -1e+09, 1e+09, 10));
		_dbSpinViewMapY = new JSpinner(new SpinnerNumberModel(0, -1e+09, 1e+09, 10));
		_dbSpinViewMagni = new JSpinner(new SpinnerNumberModel(1, 0.01, 100, 0.1));
		JPanel viewSettingsPanel = new JPanel(new GridLayout(2, 3, 10, 10));
		viewSettingsPanel.add(new JLabel("Lower left corner(m):"));
		viewSettingsPanel.add(_dbSpinViewMapX);
		viewSettingsPanel.add(_dbSpinViewMapY);
		viewSettingsPanel.add(new JLabel("Scale(view/map, m/pixel):"));
		viewSettingsPanel.add(Box.createHorizontalGlue());
		viewSettingsPanel.add(_dbSpinViewMagni);
		mainPanel.add(AlignLeft(viewSettingsPanel));
		
		// Makes option settings panel
		_checkClearView = new JCheckBox("Transparency");
		_checkShowId = new JCheckBox("Show ID");
		JPanel optionPanel = new JPanel(new FlowLayout(FlowLayout.LEFT));
		optionPanel.add(_checkClearView);
		optionPanel.add(_checkShowId);
		mainPanel.add(optionPanel);
		
		// Makes background image settings panel
		_checkBackImage = new JCheckBox("Background image");
		_checkBackImage.addActionListener(this);
	    _lineEditBackFile = new JTextField();
	    _backFileButton = new JButton ("...");
	    _backFileButton.addActionListener(this);
	    _lineEditBackFile = new JTextField();
	    _lineEditBackFile.setPreferredSize(new Dimension(400, 10));
	    _dbSpinBackMapX = new JSpinner(new SpinnerNumberModel(0, -1e+09, 1e+09, 10));
	    _dbSpinBackMapY = new JSpinner(new SpinnerNumberModel(0, -1e+09, 1e+09, 10));
	    _dbSpinBackMagni = new JSpinner(new SpinnerNumberModel(1, 0.01, 100, 0.1));
	    
	    JLabel imageFileLabel = new JLabel("Image file:");
	    GridBagLayout layout = new GridBagLayout();
	    GridBagConstraints gbc = new GridBagConstraints();
        gbc.fill = GridBagConstraints.BOTH;
        gbc.gridx = 0;
        gbc.gridy = 0;
        gbc.gridwidth = 1;
        gbc.gridheight = 1;
        layout.setConstraints(imageFileLabel, gbc);
        gbc.gridx = 0;
        gbc.gridy = 1;
        gbc.gridwidth = 2;
        gbc.gridheight = 1;
        layout.setConstraints(_lineEditBackFile, gbc);
        gbc.gridx = 2;
        gbc.gridy = 1;
        gbc.gridwidth = 1;
        gbc.gridheight = 1;
        layout.setConstraints(_backFileButton, gbc);
        JPanel backgroundFilePanel = new JPanel(layout);
        backgroundFilePanel.add(imageFileLabel);
        backgroundFilePanel.add(_lineEditBackFile);
        backgroundFilePanel.add(_backFileButton);
        
	    JPanel backgroundSpinnersPanel = new JPanel(new GridLayout(2, 3, 10, 10));
		backgroundSpinnersPanel.add(new JLabel("Lower left corner(m):"));
		backgroundSpinnersPanel.add(_dbSpinBackMapX);
		backgroundSpinnersPanel.add(_dbSpinBackMapY);
		backgroundSpinnersPanel.add(new JLabel("Scale(map/background, m/pixel):"));
		backgroundSpinnersPanel.add(Box.createHorizontalGlue());
		backgroundSpinnersPanel.add(_dbSpinBackMagni);
		
		JPanel backgroundPanel = new JPanel();
		backgroundPanel.setLayout(new BoxLayout(backgroundPanel, BoxLayout.Y_AXIS));
		backgroundPanel.add(AlignLeft(_checkBackImage));
		backgroundPanel.add(AlignLeft(backgroundFilePanel));
		backgroundPanel.add(AlignLeft(backgroundSpinnersPanel));
		mainPanel.add(backgroundPanel);
		
		// Make OK/Cancel button panel
		_okButton = new JButton("OK");
		_okButton.addActionListener(this);
		_cancelButton = new JButton("Cancel");
		_cancelButton.addActionListener(this);
		JPanel buttonPane = new JPanel(new FlowLayout(FlowLayout.RIGHT));
		buttonPane.add(_cancelButton);
		buttonPane.add(_okButton);
		mainPanel.add(buttonPane);
		
		getContentPane().add(mainPanel, BorderLayout.CENTER);
		setDefaultCloseOperation(DISPOSE_ON_CLOSE);
		pack();
		setResizable(false);
		setLocationRelativeTo(parent);
	}

	public static JPanel AlignLeft(JComponent component){
		JPanel wrapper = new JPanel(new FlowLayout(FlowLayout.LEFT));
		wrapper.add(component);
		return wrapper;
	}
	
	public void init() {
		RefObject<String> backFile = new RefObject<String>("");

		_dbSpinViewMapX.setValue(MapEdit.app.getViewMapX());
		_dbSpinViewMapY.setValue(MapEdit.app.getViewMapY());
		_dbSpinViewMagni.setValue(MapEdit.app.getViewMagni());
		if (MapEdit.app.getClearView())
			_checkClearView.setSelected(true);
		else
			_checkClearView.setSelected(false);
		if (MapEdit.app.getShowId())
			_checkShowId.setSelected(true);
		else
			_checkShowId.setSelected(false);
		if (MapEdit.app.getBackImage())
			_checkBackImage.setSelected(true);
		else
			_checkBackImage.setSelected(false);
		MapEdit.app.getBackFile(backFile);
		_lineEditBackFile.setText(backFile.value);
		_lineEditBackFile.setToolTipText(backFile.value);
		_dbSpinBackMapX.setValue(MapEdit.app.getBackMapX());
		_dbSpinBackMapY.setValue(MapEdit.app.getBackMapY());
		_dbSpinBackMagni.setValue(MapEdit.app.getBackMagni());
		setEnableBackImageInfo();
	}
	
	/**
	 * Switch whether background image information setting is enable or not
	 */
	private void setEnableBackImageInfo() {
		boolean enable;

		enable = _checkBackImage.isSelected();
		_lineEditBackFile.setEnabled(enable);
		_backFileButton.setEnabled(enable);
		_dbSpinBackMapX.setEnabled(enable);
		_dbSpinBackMapY.setEnabled(enable);
		_dbSpinBackMagni.setEnabled(enable);
	}

	/**
	 * Background image check box
	 */
	private void on_checkBackImage_clicked() {
		setEnableBackImageInfo();
	}
	
	/**
	 * Background image file button
	 */
	private void on_buttonBackFile_clicked() {
		RefObject<String> backFile = new RefObject<String>(_lineEditBackFile.getText());
		if (!MapEdit.app.backFileDialog(this, backFile))
		    return;
		_lineEditBackFile.setText(backFile.value);
		_lineEditBackFile.setToolTipText(backFile.value);
	};	
	
	/**
	 * OK button
	 */
	private void on_buttonOk_clicked() {
		RefObject<String> setupFile = new RefObject<String>("");
		RefObject<Boolean> noSetupFile = new RefObject<Boolean>(false);
		
		if (_checkBackImage.isSelected())
		{
			MapEdit.app.getSetupFile(setupFile);
		    if (!MapEdit.app.getMapFrame().loadBackImage(_lineEditBackFile.getText(), setupFile.value, noSetupFile))
		    {
		        if (noSetupFile.value)
		        	JOptionPane.showMessageDialog(this, "Confirm config file.", TITLE, JOptionPane.ERROR_MESSAGE);
		        else
		        	JOptionPane.showMessageDialog(this, "Cannot load image file.", TITLE, JOptionPane.ERROR_MESSAGE);
		        return;
		    }
		}
		
		MapEdit.app.setViewMap((Double)_dbSpinViewMapX.getValue(), (Double)_dbSpinViewMapY.getValue());
		MapEdit.app.setViewMagni((Double)_dbSpinViewMagni.getValue());
		MapEdit.app.setClearVivew(_checkClearView.isSelected());
		MapEdit.app.setShowId(_checkShowId.isSelected());
		MapEdit.app.setBackImage(_checkBackImage.isSelected());
		if (_checkBackImage.isSelected())
		{
		    MapEdit.app.setBackFile(_lineEditBackFile.getText());
		    MapEdit.app.setBackMap((Double)_dbSpinBackMapX.getValue(), (Double)_dbSpinBackMapY.getValue());
		    MapEdit.app.setBackMagni((Double)_dbSpinBackMagni.getValue());
		}
		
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
		}else if(event.getSource() == _checkBackImage){
			on_checkBackImage_clicked();	
		}else if(event.getSource() == _backFileButton){
			on_buttonBackFile_clicked();
		}
	}
}
