package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.BorderLayout;
import java.awt.FlowLayout;
import java.awt.GridLayout;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;
import java.awt.event.ItemEvent;
import java.awt.event.ItemListener;
import java.io.File;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;

import javax.swing.BorderFactory;
import javax.swing.BoxLayout;
import javax.swing.ButtonGroup;
import javax.swing.JButton;
import javax.swing.JCheckBox;
import javax.swing.JComboBox;
import javax.swing.JComponent;
import javax.swing.JFileChooser;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JOptionPane;
import javax.swing.JPanel;
import javax.swing.JRadioButton;
import javax.swing.JTextField;
import javax.swing.filechooser.FileFilter;
import javax.swing.filechooser.FileNameExtensionFilter;

@SuppressWarnings("serial")
public class OSMFileImportDialog extends Dialog implements ActionListener, ItemListener{
	private static final String TITLE = "OSM file import";
	private static final String OSM2MATES_SETUP = "1.1"; // Setting file version
	private static final boolean OSM = true; // Conversion data type
	private static final boolean NO_CONFIRM = true; // Whether to confirm in conversion
	private static final int REPORT_INTV = 1000; // reporting interval

	private JTextField _osmFileTextField;
	private JButton _osmFileSelectButton;
	private JTextField _outDirectoryTextField;
	private JButton _outDirectorySelectButton;

	private JTextField _minLatitudeTextField;
	private JTextField _minLongitudeTextField;
	private JTextField _maxLatitudeTextField;
	private JTextField _maxLongitudeTextField;
	private JRadioButton _worldRadioButton;
	private JRadioButton _japanRadioButton;

	private JCheckBox _modifyingCheckBox;
	private JCheckBox _mergingIntersectionCheckBox;
	private JTextField _mergeLengthTextField;
	private JTextField _mergeFindTextField;
	private JCheckBox _forcingSingleLaneCheckBox;

	private JComboBox<String> _osmLaneTypeComboBox;
	private JTextField _numberOfLanesTextField;

	private JButton _importButton;
	private JButton _cancelButton;

	protected OSM2MapEditSetup setup;

	enum OSMLaneType {
		MOTORWAY("Motorway"),
		MOTORWAY_LINK("Motorway link"),
		TRUNK("Trunk"),
		TRUNK_LINK("Trunk link"),
		PRIMARY("Primary"),
		PRIMARY_LINK("Primary link"),
		SECONDARY("Secondary"),
		TERTIARY("Tertiary"),
		UNCLASSIFIED("Unclassified"),
		RESIDENTIAL("Residential");

		public final String label;
		private OSMLaneType(String label) {
			this.label = label;
		}
		public String toString() {
			return label;
		}
	}
	HashMap<String, Integer> _numLanesForEachLaneType = new HashMap<>();

	public OSMFileImportDialog(JFrame parent) {
		super(parent, TITLE);

		setup = null;

		List<String> osmLaneTypes = new ArrayList<String>();
		for (OSMLaneType type : OSMLaneType.values()) {
			osmLaneTypes.add(type.toString());
			_numLanesForEachLaneType.put(type.toString(), 1);
		}

		JPanel mainPanel = new JPanel();
		mainPanel.setLayout(new BoxLayout(mainPanel, BoxLayout.Y_AXIS));
		mainPanel.setBorder(BorderFactory.createEmptyBorder(20, 20, 0, 20));

		// Setup filePanel
		_osmFileTextField = new JTextField();
		_osmFileSelectButton = new JButton("...");
		_osmFileSelectButton.addActionListener(this);
		_outDirectoryTextField = new JTextField();
		_outDirectorySelectButton = new JButton("...");
		_outDirectorySelectButton.addActionListener(this);
		JPanel filePanel = new JPanel(new GridLayout(2, 2));
		filePanel.add(
				MakeLabeledControl("OSM file",
						MakeHolizontalControl(_osmFileTextField, _osmFileSelectButton)));
		filePanel.add(
				MakeLabeledControl("Output directory",
						MakeHolizontalControl(_outDirectoryTextField, _outDirectorySelectButton)));
		mainPanel.add(filePanel);

		// Setup rangeValuesPanel
		_minLatitudeTextField = new JTextField("-10000");
		_minLongitudeTextField = new JTextField("-10000");
		_maxLatitudeTextField = new JTextField("10000");
		_maxLongitudeTextField = new JTextField("10000");
		JPanel rangeValuesPanel = new JPanel(new GridLayout(4, 2));
		rangeValuesPanel.add(MakeLabeledControl("Minimum latitude", _minLatitudeTextField));
		rangeValuesPanel.add(MakeLabeledControl("Minimum longitude", _minLongitudeTextField));
		rangeValuesPanel.add(MakeLabeledControl("Maximum latitude", _maxLatitudeTextField));
		rangeValuesPanel.add(MakeLabeledControl("Maximum longitude", _maxLongitudeTextField));

		// Setup geoSystemPanel
		_worldRadioButton = new JRadioButton("World", true);
		_japanRadioButton = new JRadioButton("Japan", false);
		ButtonGroup geoSystemButtonGroup = new ButtonGroup();
		geoSystemButtonGroup.add(_worldRadioButton);
		geoSystemButtonGroup.add(_japanRadioButton);
		JPanel geoSystemPanel = new JPanel();
		geoSystemPanel.setLayout(new BoxLayout(geoSystemPanel, BoxLayout.X_AXIS));
		geoSystemPanel.setBorder(BorderFactory.createTitledBorder("Geodetic system"));
		geoSystemPanel.add(_worldRadioButton);
		geoSystemPanel.add(_japanRadioButton);

		// Setup rangePanel with rangeValuesPanel and geoSystemPanel
		JPanel rangePanel = new JPanel();
		rangePanel.setLayout(new BoxLayout(rangePanel, BoxLayout.Y_AXIS));
		rangePanel.add(rangeValuesPanel);
		rangePanel.add(MakeLeftAlignedControl(geoSystemPanel));
		rangePanel.setBorder(BorderFactory.createTitledBorder("Range"));
		mainPanel.add(rangePanel);

		// Set up data modify panel
		JPanel modifyingPanel = new JPanel();
		modifyingPanel.setLayout(new BoxLayout(modifyingPanel, BoxLayout.Y_AXIS));
		modifyingPanel.setBorder(BorderFactory.createTitledBorder("Modify data"));
		_modifyingCheckBox = new JCheckBox("Modify");
		_modifyingCheckBox.addActionListener(this);
		_mergingIntersectionCheckBox = new JCheckBox("Merge intersection");
		_mergingIntersectionCheckBox.addActionListener(this);
		_mergeLengthTextField = new JTextField("30");
		_mergeFindTextField = new JTextField("1");
		JPanel mergingIntersectionsPanel = new JPanel();
		mergingIntersectionsPanel.setLayout(new BoxLayout(mergingIntersectionsPanel, BoxLayout.Y_AXIS));
		mergingIntersectionsPanel.setBorder(BorderFactory.createTitledBorder("Merge intersections"));
		mergingIntersectionsPanel.add(MakeLeftAlignedControl(_mergingIntersectionCheckBox));
		mergingIntersectionsPanel.add(MakeLabeledControl("Range in distance", _mergeLengthTextField));
		mergingIntersectionsPanel.add(MakeLabeledControl("Range in count of next intersection", _mergeFindTextField));
		_forcingSingleLaneCheckBox = new JCheckBox("Force to be single lane");
		JPanel numberOfLanesPanel = new JPanel();
		numberOfLanesPanel.setLayout(new BoxLayout(numberOfLanesPanel, BoxLayout.Y_AXIS));
		numberOfLanesPanel.setBorder(BorderFactory.createTitledBorder("Number of lanes"));
		_osmLaneTypeComboBox = new JComboBox<>(osmLaneTypes.toArray(new String[osmLaneTypes.size()]));
		_osmLaneTypeComboBox.addItemListener(this);
		_numberOfLanesTextField = new JTextField("1");
		numberOfLanesPanel.add(MakeLabeledControl("Lane type", _osmLaneTypeComboBox));
		numberOfLanesPanel.add(MakeLabeledControl("Lanes", _numberOfLanesTextField));
		modifyingPanel.add(MakeLeftAlignedControl(_modifyingCheckBox));
		modifyingPanel.add(mergingIntersectionsPanel);
		modifyingPanel.add(MakeLeftAlignedControl(_forcingSingleLaneCheckBox));
		modifyingPanel.add(numberOfLanesPanel);
		mainPanel.add(modifyingPanel);

		// Setup import/cancel button panel
		JPanel buttonsPanel = new JPanel();
		buttonsPanel.setBorder(BorderFactory.createEmptyBorder(10, 20, 20, 20));
		buttonsPanel.setLayout(new FlowLayout(FlowLayout.RIGHT));
		_importButton = new JButton("Import");
		_importButton.addActionListener(this);
		_cancelButton = new JButton("Cancel");
		_cancelButton.addActionListener(this);
		buttonsPanel.add(_importButton);
		buttonsPanel.add(_cancelButton);

		// set control's initial state
		on_modifyingCheckButton_clicked();

		getContentPane().add(mainPanel, BorderLayout.CENTER);
		getContentPane().add(buttonsPanel, BorderLayout.SOUTH);
		setDefaultCloseOperation(DISPOSE_ON_CLOSE);
		pack();
		setMinimumSize(getPreferredSize());
		setResizable(true);
		setLocationRelativeTo(parent);
	}

	private static JPanel MakeLabeledControl(String label, JComponent component) {
		JPanel p = new JPanel(new GridLayout(1, 2));
		p.add(new JLabel(label));
		p.add(component);
		return p;
	}
	private static JPanel MakeLeftAlignedControl(JComponent component) {
		JPanel p = new JPanel(new FlowLayout(FlowLayout.LEFT));
		p.add(component);
		return p;
	}
	private static JPanel MakeHolizontalControl(JComponent... components) {
		JPanel p = new JPanel();
		p.setLayout(new BoxLayout(p, BoxLayout.X_AXIS));
		for(JComponent c : components) {
			p.add(c);
		}
		return p;
	}

	/**
	 * OSM file select button
	 */
	private void on_buttonOsmFileSelect_clicked() {
		JFileChooser fileChooser = new JFileChooser();
		fileChooser.setMultiSelectionEnabled(false);
		{
			String current_path = _osmFileTextField.getText();
			if (current_path != null && !current_path.isEmpty()) {
				fileChooser.setSelectedFile(new File(current_path));
			}
		}

		// set filters
		FileNameExtensionFilter osmFillter = new FileNameExtensionFilter("OSM file (*.osm)", "osm");
		fileChooser.setAcceptAllFileFilterUsed(false);
		fileChooser.addChoosableFileFilter(osmFillter);
		fileChooser.addChoosableFileFilter(new FileFilter() {
			@Override
			public boolean accept(File file){
				return true;
			}
			@Override
			public String getDescription(){
				return "All files (*.*)";
			}
		});
		fileChooser.setFileFilter(osmFillter);

		if (fileChooser.showOpenDialog(this) == JFileChooser.APPROVE_OPTION){
			File file = fileChooser.getSelectedFile();
		    _osmFileTextField.setText(file.getAbsolutePath());
	    }
	}

	/**
	 * Output directory select button
	 */
	private void on_buttonOutDirectorySelect_clicked() {
		JFileChooser fileChooser = new JFileChooser();
		fileChooser.setMultiSelectionEnabled(false);
		fileChooser.setFileSelectionMode(JFileChooser.DIRECTORIES_ONLY);
		{
			String current_path = _outDirectoryTextField.getText();
			if (current_path != null && !current_path.isEmpty()) {
				fileChooser.setSelectedFile(new File(current_path));
			}
		}

		// set filters
		fileChooser.setAcceptAllFileFilterUsed(false);
		fileChooser.setFileFilter(new FileFilter(){
			@Override
			public boolean accept(File f) {
				return f.isDirectory();
            }
			@Override
			public String getDescription() {
				return "Directories only";
			}
        });

		if (fileChooser.showOpenDialog(this) == JFileChooser.APPROVE_OPTION){
			File file = fileChooser.getSelectedFile();
			_outDirectoryTextField.setText(file.getAbsolutePath());
	    }
	}

	/**
	 * Modify check button
	 */
	private void on_modifyingCheckButton_clicked() {
		boolean isModifying = _modifyingCheckBox.isSelected();
		boolean isMergingIntersection = _mergingIntersectionCheckBox.isSelected();
		_mergingIntersectionCheckBox.setEnabled(isModifying);
		_forcingSingleLaneCheckBox.setEnabled(isModifying);
		_mergeFindTextField.setEnabled(isModifying);
		_mergeLengthTextField.setEnabled(isModifying && isMergingIntersection);
	}

	/**
	 * Modify check button
	 */
	private void on_mergingIntersectionButton_clicked() {
		boolean isModifying = _modifyingCheckBox.isSelected();
		boolean isMergingIntersection = _mergingIntersectionCheckBox.isSelected();
		_mergeLengthTextField.setEnabled(isModifying && isMergingIntersection);
	}

	public OSM2MapEditSetup getSetup () {
		return setup;
	}

	/**
	 * Import button
	 */
	private void on_buttonImport_clicked() {
//		OSM2MapEditSetup setup = new OSM2MapEditSetup();
		setup = new OSM2MapEditSetup();
		setup.setOSM2MatesSetup(OSM2MATES_SETUP);
		setup.setOSM(OSM);
		setup.setNoConfirm(NO_CONFIRM);
		setup.setReportIntv(REPORT_INTV);

		// Set input/output
		String osmFile = _osmFileTextField.getText();
		String outDirectory = _outDirectoryTextField.getText();
		if(osmFile.isEmpty() || outDirectory.isEmpty()){
			JOptionPane.showMessageDialog(
				this,
				"OSM file or Output directory is not set. Please set them.",
				"Information",
				JOptionPane.ERROR_MESSAGE);
			return;
		}
		setup.setInputOSMFile(osmFile);
		setup.setOutputDirectory(outDirectory);

		// Set Range parameters
		double minLatitude = -10000;
		double minLongitude = -10000;
		double maxLatitude = 10000;
		double maxLongitude = 10000;
		try{
			minLatitude = Double.parseDouble(_minLatitudeTextField.getText());
			minLongitude = Double.parseDouble(_minLongitudeTextField.getText());
			maxLatitude = Double.parseDouble(_maxLatitudeTextField.getText());
			maxLongitude = Double.parseDouble(_maxLongitudeTextField.getText());
		}catch(NumberFormatException e){
			JOptionPane.showMessageDialog(
				this,
				"The values in \"Range\" section are invalid. Please set numerical values.",
				"Information",
				JOptionPane.ERROR_MESSAGE);
			return;
		}
		boolean isJapan = _japanRadioButton.isSelected();
		setup.setLatMin(minLatitude);
		setup.setLatMax(maxLatitude);
		setup.setLonMin(minLongitude);
		setup.setLonMax(maxLongitude);
		setup.setLatLonJapan(isJapan);

		boolean isModifying = _modifyingCheckBox.isSelected();
		setup.setModify(isModifying);

		if(isModifying){
			double mergeLength = -1.0;
			int mergeFind = 15;
			try{
				if(_mergingIntersectionCheckBox.isSelected()){
					mergeLength = Double.parseDouble(_mergeLengthTextField.getText());
				}
				mergeFind = Integer.parseInt(_mergeFindTextField.getText());
			}catch(NumberFormatException e){
				JOptionPane.showMessageDialog(
				this,
				"The values in \"Merge intersection\" section are invalid. Please set numerical values.",
				"Information",
				JOptionPane.ERROR_MESSAGE);
				return;
			}
			int forcingSingleLane = _forcingSingleLaneCheckBox.isSelected() ? 100 : -1;

			setup.setModMergeLen(mergeLength);
			setup.setModeMergeFind(mergeFind);
			setup.setModForceOneLane(forcingSingleLane);
		}

		setup.setOsmLaneMotortway(_numLanesForEachLaneType.get(OSMLaneType.MOTORWAY.toString()));
		setup.setOsmLaneMortotwayLink(_numLanesForEachLaneType.get(OSMLaneType.MOTORWAY_LINK.toString()));
		setup.setOsmLaneTrunk(_numLanesForEachLaneType.get(OSMLaneType.TRUNK.toString()));
		setup.setOsmLaneTrunkLink(_numLanesForEachLaneType.get(OSMLaneType.TRUNK_LINK.toString()));
		setup.setOsmLanePrimary(_numLanesForEachLaneType.get(OSMLaneType.PRIMARY.toString()));
		setup.setOsmLanePrimaryLink(_numLanesForEachLaneType.get(OSMLaneType.PRIMARY_LINK.toString()));
		setup.setOsmLaneSecondary(_numLanesForEachLaneType.get(OSMLaneType.SECONDARY.toString()));
		setup.setOsmLaneTertiary(_numLanesForEachLaneType.get(OSMLaneType.TERTIARY.toString()));
		setup.setOsmLaneUnclassified(_numLanesForEachLaneType.get(OSMLaneType.UNCLASSIFIED.toString()));
		setup.setOsmLaneResudential(_numLanesForEachLaneType.get(OSMLaneType.RESIDENTIAL.toString()));

		done (Dialog.DialogCode.Accepted);

		// move to this.getSetup() & OSMImporter#writeSettings()
//		try{
//			String tmpDir = System.getenv("TEMP");
//			if (tmpDir == null) {
//				tmpDir = System.getProperty("java.io.tmpdir");
//			}
//			// workingDir
//			// JDK11 compatible
//			//String workingDir = Files.createTempDirectory(Path.of(tmpDir), "mapedit-").toFile().getAbsolutePath();
//			// String workingDir = Files.createDirectories(Path.of(tmpDir, "for-dev")).toFile().getAbsolutePath();
//			//Path setupFile = Path.of(workingDir, "osm2mates_setup.txt");
//			// JDK8 compatible
//			File workingDir = Files.createTempDirectory(new File(tmpDir).toPath(), "mapedit-").toFile().getAbsoluteFile();
//			Path setupFile = new File(workingDir, "osm2mates_setup.txt").toPath();
//			setup.write(setupFile.toString());
//			System.out.println(setupFile.toString());
//		} catch (IOException e) {
//			System.out.println(e);
//		}
	}

	/**
	 * Cancel button
	 */
	private void on_buttonCancel_clicked() {
		done(Dialog.DialogCode.Rejected);
	}

	@Override
	public void actionPerformed(ActionEvent event) {
		Object source = event.getSource();
		if(source == _importButton){
			on_buttonImport_clicked();
		}else if(source == _cancelButton){
			on_buttonCancel_clicked();
		}else if(source == _osmFileSelectButton) {
			on_buttonOsmFileSelect_clicked();
		}else if(source == _outDirectorySelectButton) {
			on_buttonOutDirectorySelect_clicked();
		}else if(source == _modifyingCheckBox) {
			on_modifyingCheckButton_clicked();
		}else if(source == _mergingIntersectionCheckBox){
			on_mergingIntersectionButton_clicked();
		}
	}

	@Override
	public void itemStateChanged(ItemEvent event) {
		if(event.getSource() == _osmLaneTypeComboBox){
			String selectedType = (String) event.getItem();
			if (!_numLanesForEachLaneType.containsKey(selectedType)) {
				return;
			}
			if (event.getStateChange() == ItemEvent.SELECTED) {
				_numberOfLanesTextField.setText(_numLanesForEachLaneType.get(selectedType).toString());
			}else if(event.getStateChange() == ItemEvent.DESELECTED){
				try{
					_numLanesForEachLaneType.put(selectedType, Integer.parseInt(_numberOfLanesTextField.getText()));
				}catch(NumberFormatException e){
					System.err.println(String.format("Invalid value \"%s\" was set. It will be ignored.", _numberOfLanesTextField.getText()));
				}
			}
		}
	}
}
