package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.BorderLayout;
import java.awt.Dimension;
import java.awt.FlowLayout;
import java.awt.GridLayout;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;
import java.awt.event.InputEvent;
import java.awt.event.KeyEvent;
import java.awt.event.WindowEvent;
import java.awt.event.WindowListener;
import java.io.File;
import java.util.Iterator;

import javax.swing.ImageIcon;
import javax.swing.JButton;
import javax.swing.JCheckBoxMenuItem;
import javax.swing.JFileChooser;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JMenu;
import javax.swing.JMenuBar;
import javax.swing.JMenuItem;
import javax.swing.JOptionPane;
import javax.swing.JPanel;
import javax.swing.JPopupMenu;
import javax.swing.JScrollPane;
import javax.swing.JTextArea;
import javax.swing.JToggleButton;
import javax.swing.JToolBar;
import javax.swing.KeyStroke;
import javax.swing.border.EmptyBorder;
import javax.swing.filechooser.FileFilter;
import javax.swing.filechooser.FileNameExtensionFilter;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.resource.ResourceManager;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.util.ProcessProgressObserver;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.util.ProcessProgressWorker;

public class MainWindow extends JFrame implements WindowListener, ActionListener {
	private static final long serialVersionUID = 1L;
	private static final String MAINTITLE = "MapEditor for ADVENTURE_Mates"; // Main window title
	private static final String TITLE = "MapEditor"; // Dialog title
	private static final String ABOUT = "MapEditor for ADVENTURE_Mates (C) 2014 ADVENTURE Project";

	public enum EditMode {
		select, large, intsec, road, roadRepl
	};

	private EditMode _editMode; // Indicating current edit mode
	private Boolean _lane2;
	private JLabel _statusBar;
	JPopupMenu _contextMenu;

	// Action commands
	private static final String NEW = "NEW";
	private static final String OPEN = "OPEN";
	private static final String IMPORT_OSM = "IMPORT_OSM";
	private static final String SAVE = "SAVE";
	private static final String SAVE_AS = "SAVE_AS";
	private static final String SETTING = "SETTING";
	private static final String TEST_DATA = "TEST_DATA";
	private static final String QUIT = "QUIT";
	private static final String UNDO = "Undo";
	private static final String REDO = "Redo";
	private static final String SELECTION = "SELECTION";
	private static final String SIMPLE_VIEW = "SIMPLE_VIEW";
	private static final String INTERSECTION = "INTERSECTION";
	private static final String SECTION = "SECTION";
	private static final String REPLACE_SECTION = "REPLACE_SECTION";
	private static final String SELECTION_1LANE = "SELECTION_1LANE";
	private static final String SELECTION_2LANES = "SELECTION_2LANES";
	private static final String ZOOM_IN = "ZOOM_IN";
	private static final String ZOOM_OUT = "ZOOM_OUT";
	private static final String JUMP_TO_INTERSECTION = "JUMP_TO_INTERSECTION";
	private static final String ROADMAP_INFO = "ROADMAP_INFO";
	private static final String ABOUT_MAPEDITOR = "ABOUT_MAPEDITOR";
	private static final String REMOVE_INDEPENDENT_NODES_AND_LINKS = "REMOVE_INDEPENDENT_NODES_AND_LINKS";
	private static final String INTEGRATE_NODES_AND_LINKS = "INTEGRATE_NODES_AND_LINKS";
	private static final String COMBINE_REDUNDANT_LINKS = "COMBINE_REDUNDANT_LINKS";

	private JMenuItem _undoMenuItem;
	private JMenuItem _redoMenuItem;
	private JCheckBoxMenuItem _selectMenuItem;
	private JCheckBoxMenuItem _intersectionMenuItem;
	private JCheckBoxMenuItem _sectionMenuItem;
	private JCheckBoxMenuItem _replaceSectionMenuItem;
	private JCheckBoxMenuItem _section1LaneMenuItem;
	private JCheckBoxMenuItem _section2LanesMenuItem;
	private JCheckBoxMenuItem _simpleViewMenuItem;

	private JCheckBoxMenuItem _selectContextMenuItem;
	private JCheckBoxMenuItem _intersectionContextMenuItem;
	private JCheckBoxMenuItem _sectionContextMenuItem;
	private JCheckBoxMenuItem _replaceSectionContextMenuItem;
	private JCheckBoxMenuItem _section1LaneContextMenuItem;
	private JCheckBoxMenuItem _section2LanesContextMenuItem;

	private JToggleButton _selectButton;
	private JToggleButton _simpleViewButton;
	private JToggleButton _intersectionButton;
	private JToggleButton _sectionButton;
	private JToggleButton _replaceSectionButton;
	private JToggleButton _section1LaneButton;
	private JToggleButton _section2LanesButton;
  private JMenuItem _conngraphFilterMenuItem;
  private JMenuItem _osmendaggFilterMenuItem;
  private JMenuItem _osmwayconFilterMenuItem;

	private static final ImageIcon APP_ICON = new ImageIcon("icon/map_editor.png");

	public MainWindow(JFrame parent) {
		super("");
		setDefaultCloseOperation(JFrame.EXIT_ON_CLOSE);
    	setIconImage(APP_ICON.getImage());

		_contextMenu = initContextMenu();
		JMenuBar menubar = initMenu();
		setJMenuBar(menubar);

		JToolBar toolBar = initToolBar();
		toolBar.setComponentPopupMenu(_contextMenu);
		add(toolBar, BorderLayout.NORTH);

		// Create Status bar
		JPanel bar = new JPanel(new FlowLayout(FlowLayout.LEFT));
		bar.setLayout(new GridLayout(1,1));
		_statusBar = new JLabel("");
		_statusBar.setBorder(new EmptyBorder(0,5,0,0));
		_statusBar.setPreferredSize(new Dimension(100, 20));
		bar.add(_statusBar);
		bar.setComponentPopupMenu(_contextMenu);
		add(bar, BorderLayout.SOUTH);

		pack();
		setSize(600, 400);
		addWindowListener(this);
	}

	private JCheckBoxMenuItem makeCheckBoxMenuItem(String text, String actionCommand, int mnemonic){
		return makeCheckBoxMenuItem(text, actionCommand, mnemonic, null);
	}
	private JCheckBoxMenuItem makeCheckBoxMenuItem(String text, String actionCommand, int mnemonic, KeyStroke keyStroke){
		JCheckBoxMenuItem menuItem = new JCheckBoxMenuItem(text);
		menuItem.setMnemonic(mnemonic);
		menuItem.setActionCommand(actionCommand);
		menuItem.addActionListener(this);
		if(keyStroke != null){
			menuItem.setAccelerator(keyStroke);
		}
		return menuItem;
	}

	private JMenuItem makeMenuItem(String text, String actionCommand, int mnemonic){
		return makeMenuItem(text, actionCommand, mnemonic, null);
	}
	private JMenuItem makeMenuItem(String text, String actionCommand, int mnemonic, KeyStroke keyStroke){
		JMenuItem menuItem = new JMenuItem(text);
		menuItem.setMnemonic(mnemonic);
		menuItem.setActionCommand(actionCommand);
		menuItem.addActionListener(this);
		if(keyStroke != null){
			menuItem.setAccelerator(keyStroke);
		}
		return menuItem;
	}

	private JToggleButton makeToggleButton(ImageIcon icon, String actionCommand, String text){
		JToggleButton button = new JToggleButton(icon);
		button.addActionListener(this);
		button.setActionCommand(actionCommand);
		button.setToolTipText(text);
		return button;
	}
	private JButton makeButton(ImageIcon icon, String actionCommand, String text){
		JButton button = new JButton(icon);
		button.addActionListener(this);
		button.setActionCommand(actionCommand);
		button.setToolTipText(text);
		return button;
	}

	private JPopupMenu initContextMenu() {
		_selectContextMenuItem = makeCheckBoxMenuItem("Select", SELECTION, KeyEvent.VK_S);
		_intersectionContextMenuItem = makeCheckBoxMenuItem("Intersection", INTERSECTION, KeyEvent.VK_I, KeyStroke.getKeyStroke('I', InputEvent.CTRL_DOWN_MASK));
		_sectionContextMenuItem = makeCheckBoxMenuItem("Section(R)", SECTION, KeyEvent.VK_R, KeyStroke.getKeyStroke('R', InputEvent.CTRL_DOWN_MASK));
		_replaceSectionContextMenuItem = makeCheckBoxMenuItem("Replace section", REPLACE_SECTION, KeyEvent.VK_P, KeyStroke.getKeyStroke('P', InputEvent.CTRL_DOWN_MASK));
		_section1LaneContextMenuItem = makeCheckBoxMenuItem("Section[1 lane each way](D)", SELECTION_1LANE, KeyEvent.VK_D);
		_section2LanesContextMenuItem = makeCheckBoxMenuItem("Section[2 lanes each way](F)", SELECTION_2LANES, KeyEvent.VK_F);

		JPopupMenu menu = new JPopupMenu();
		menu.add(_selectContextMenuItem);
		menu.addSeparator();
		menu.add(_intersectionContextMenuItem);
		menu.addSeparator();
		menu.add(_sectionContextMenuItem);
		menu.add(_replaceSectionContextMenuItem);
		menu.addSeparator();
		menu.add(_section1LaneContextMenuItem);
		menu.add(_section2LanesContextMenuItem);
		menu.addSeparator();
		menu.add(makeMenuItem("Setting(O)", SETTING, KeyEvent.VK_O, KeyStroke.getKeyStroke('O', InputEvent.ALT_DOWN_MASK)));
		menu.addSeparator();
		menu.add(makeMenuItem("Jump to intersection(G)", JUMP_TO_INTERSECTION, KeyEvent.VK_G));
		return menu;
	}

	private JMenuBar initMenu() {
		// Creates "File" menu
		JMenu fileMenu = new JMenu("File");
		fileMenu.setMnemonic(KeyEvent.VK_F);
		fileMenu.add(makeMenuItem("New", NEW, KeyEvent.VK_N, KeyStroke.getKeyStroke('N', InputEvent.CTRL_DOWN_MASK)));
		fileMenu.add(makeMenuItem("Open", OPEN, KeyEvent.VK_O, KeyStroke.getKeyStroke('O', InputEvent.CTRL_DOWN_MASK)));

		JMenuItem osmImportMenuItem = makeMenuItem("Import OSM", IMPORT_OSM, KeyEvent.VK_I, KeyStroke.getKeyStroke('I', InputEvent.CTRL_DOWN_MASK));
		osmImportMenuItem.setEnabled(OSMImporter.getInstance().hasCoomandPath());
		fileMenu.add(osmImportMenuItem);
		//fileMenu.add(makeMenuItem("Import OSM", IMPORT_OSM, KeyEvent.VK_I, KeyStroke.getKeyStroke('I', InputEvent.CTRL_DOWN_MASK)));
		fileMenu.addSeparator();
		fileMenu.add(makeMenuItem("Save", SAVE, KeyEvent.VK_S, KeyStroke.getKeyStroke('S', InputEvent.CTRL_DOWN_MASK)));
		fileMenu.add(makeMenuItem("Save as", SAVE_AS, KeyEvent.VK_A));
		fileMenu.addSeparator();
		fileMenu.add(makeMenuItem("Setting(O)", SETTING, KeyEvent.VK_O,KeyStroke.getKeyStroke('O', InputEvent.ALT_DOWN_MASK)));
		fileMenu.addSeparator();
		fileMenu.add(makeMenuItem("Test Data", TEST_DATA, KeyEvent.VK_T));
		fileMenu.addSeparator();
		fileMenu.add(makeMenuItem("Quit", QUIT, KeyEvent.VK_Q, KeyStroke.getKeyStroke('Q', InputEvent.CTRL_DOWN_MASK)));

		// Creates "Edit" menu
		_undoMenuItem = makeMenuItem("Undo", UNDO, KeyEvent.VK_U, KeyStroke.getKeyStroke('Z', InputEvent.CTRL_DOWN_MASK));
		_undoMenuItem.setEnabled(false);
		_redoMenuItem = makeMenuItem("Redo", REDO, KeyEvent.VK_R, KeyStroke.getKeyStroke('Y', InputEvent.CTRL_DOWN_MASK));
		_redoMenuItem.setEnabled(false);
		_selectMenuItem = makeCheckBoxMenuItem("Select", SELECTION, KeyEvent.VK_S);
		_simpleViewMenuItem = makeCheckBoxMenuItem("Simple view", SIMPLE_VIEW, KeyEvent.VK_L);
		_intersectionMenuItem = makeCheckBoxMenuItem("Intersection", INTERSECTION, KeyEvent.VK_I, KeyStroke.getKeyStroke('I', InputEvent.CTRL_DOWN_MASK));
		_sectionMenuItem = makeCheckBoxMenuItem("Section(R)", SECTION, KeyEvent.VK_R, KeyStroke.getKeyStroke('R', InputEvent.CTRL_DOWN_MASK));
		_replaceSectionMenuItem = makeCheckBoxMenuItem("Replace section", REPLACE_SECTION, KeyEvent.VK_P, KeyStroke.getKeyStroke('P', InputEvent.CTRL_DOWN_MASK));
		_section1LaneMenuItem = makeCheckBoxMenuItem("Section[1 lane each way](D)", SELECTION_1LANE, KeyEvent.VK_D);
		_section2LanesMenuItem = makeCheckBoxMenuItem("Section[2 lanes each way](F)", SELECTION_2LANES, KeyEvent.VK_F);
		JMenu editMenu = new JMenu("Edit");
		editMenu.setMnemonic(KeyEvent.VK_E);
		editMenu.add(_undoMenuItem);
		editMenu.add(_redoMenuItem);
		editMenu.addSeparator();
		editMenu.add(_selectMenuItem);
		editMenu.add(_simpleViewMenuItem);
		editMenu.addSeparator();
		editMenu.add(_intersectionMenuItem);
		editMenu.addSeparator();
		editMenu.add(_sectionMenuItem);
		editMenu.add(_replaceSectionMenuItem);
		editMenu.addSeparator();
		editMenu.add(_section1LaneMenuItem);
		editMenu.add(_section2LanesMenuItem);
		editMenu.addSeparator();
		editMenu.add(makeMenuItem("Zoom in", ZOOM_IN, KeyEvent.VK_Z));
		editMenu.add(makeMenuItem("Zoom out", ZOOM_OUT, KeyEvent.VK_O));
		editMenu.addSeparator();
		editMenu.add(makeMenuItem("Jump to intersection(G)", JUMP_TO_INTERSECTION, KeyEvent.VK_G));

    // Creates "Filter" menu
    JMenu filterMenu = new JMenu("Filter");
    _conngraphFilterMenuItem = makeMenuItem("Remove Independent Nodes & Links", REMOVE_INDEPENDENT_NODES_AND_LINKS,
        KeyEvent.VK_I, KeyStroke.getKeyStroke('I', InputEvent.CTRL_DOWN_MASK));
    _osmendaggFilterMenuItem = makeMenuItem("Integrate Nodes and Links", INTEGRATE_NODES_AND_LINKS, KeyEvent.VK_O,
        KeyStroke.getKeyStroke('O', InputEvent.CTRL_DOWN_MASK));
    _osmwayconFilterMenuItem = makeMenuItem("Combine Redundant Links", COMBINE_REDUNDANT_LINKS, KeyEvent.VK_C,
        KeyStroke.getKeyStroke('C', InputEvent.CTRL_DOWN_MASK));
    filterMenu.add(_conngraphFilterMenuItem);
    filterMenu.add(_osmendaggFilterMenuItem);
    filterMenu.add(_osmwayconFilterMenuItem);

		
		// Creates "Info" menu
		JMenu infoMenu = new JMenu("Info");
		infoMenu.setMnemonic(KeyEvent.VK_I);
		infoMenu.add(makeMenuItem("Roadmap info", ROADMAP_INFO, KeyEvent.VK_I));

		// Creates "Help" menu
		JMenu helpMenu = new JMenu("Help");
		helpMenu.setMnemonic(KeyEvent.VK_H);
		helpMenu.add(makeMenuItem("About MapEditor", ABOUT_MAPEDITOR, KeyEvent.VK_A));

		JMenuBar menubar = new JMenuBar();
		menubar.add(fileMenu);
		menubar.add(editMenu);
		menubar.add(filterMenu);
		menubar.add(infoMenu);
		menubar.add(helpMenu);

		return menubar;
	}

	private JToolBar initToolBar() {
		_selectButton = makeToggleButton(new ImageIcon("icon/tool_select.png"), SELECTION, "Select");
		_simpleViewButton = makeToggleButton(new ImageIcon("icon/tool_large.png"), SIMPLE_VIEW, "Simple view");
		_intersectionButton = makeToggleButton(new ImageIcon("icon/tool_intsec.png"), INTERSECTION, "Edit intersection");
		_sectionButton = makeToggleButton(new ImageIcon("icon/tool_road.png"), SECTION, "Edit section");
		_replaceSectionButton = makeToggleButton(new ImageIcon("icon/tool_road_repl.png"), REPLACE_SECTION, "Replace section");
		_section1LaneButton = makeToggleButton(new ImageIcon("icon/line2.png"), SELECTION_1LANE, "Create section[1 lanes each way]");
		_section2LanesButton = makeToggleButton(new ImageIcon("icon/line4.png"), SELECTION_2LANES, "Create section[2 lanes each way]");

		JToolBar toolBar = new JToolBar();
		toolBar.add(_selectButton);
		toolBar.add(_simpleViewButton);
		toolBar.addSeparator();
		toolBar.add(_intersectionButton);
		toolBar.addSeparator();
		toolBar.add(_sectionButton);
		toolBar.add(_replaceSectionButton);
		toolBar.addSeparator();
		toolBar.add(_section1LaneButton);
		toolBar.add(_section2LanesButton);
		toolBar.add(makeButton(new ImageIcon("icon/tool_zoom_in.png"), ZOOM_IN, "Zoom in"));
		toolBar.add(makeButton(new ImageIcon("icon/tool_zoom_out.png"), ZOOM_OUT, "Zoom out"));

		toolBar.setFloatable(true);
		return toolBar;
	}

	@Override
	public void actionPerformed(ActionEvent event) {
		String command = event.getActionCommand();

		if (command.equals(NEW)) {
			on_actionFileNew_triggered();
		} else if (command.equals(OPEN)) {
			on_actionFileOpen_triggered();
		} else if (command.equals(IMPORT_OSM)) {
			on_actionFileImportOSM_triggered();
		} else if (command.equals(SAVE)) {
			on_actionFileSave_triggered();
		} else if (command.equals(SAVE_AS)) {
			on_actionFileSaveAs_triggered();
		} else if (command.equals(SETTING)) {
			on_actionFileOption_triggered();
		} else if (command.equals(TEST_DATA)) {
			on_actionFileTestData_triggered();
		} else if (command.equals(QUIT)) {
			on_actionExit_triggered();
		} else if (command.equals(UNDO)) {
			on_actionUndo_triggered();
		} else if (command.equals(REDO)) {
			on_actionRedo_triggered();
		} else if (command.equals(SELECTION)) {
			on_actionSelect_triggered();
		} else if (command.equals(SIMPLE_VIEW)) {
			on_actionLarge_triggered();
		} else if (command.equals(INTERSECTION)) {
			on_actionIntsec_triggered();
		} else if (command.equals(SECTION)) {
			on_actionRoad_triggered();
		} else if (command.equals(REPLACE_SECTION)) {
			on_actionRoadRepl_triggered();
		} else if (command.equals(SELECTION_1LANE)) {
			on_actionLane2_triggered();
		} else if (command.equals(SELECTION_2LANES)) {
			on_actionLane4_triggered();
		} else if (command.equals(ZOOM_IN)) {
			on_actionZoomIn_triggered();
		} else if (command.equals(ZOOM_OUT)) {
			on_actionZoomOut_triggered();
		} else if (command.equals(JUMP_TO_INTERSECTION)) {
			on_actionDirJump_triggered();
		} else if (command.equals(ROADMAP_INFO)) {
			on_actionAllInfo_triggered();
		} else if (command.equals(ABOUT_MAPEDITOR)) {
			on_actionAbout_triggered();
		}
	}

	public void terminate() {
		// Do Nothing
	};

	@Override
	public void windowActivated(WindowEvent arg0) {
		// Do Nothing
	}

	@Override
	public void windowClosed(WindowEvent arg0) {
		if (!MapEdit.app.getMap().isNoData()) {
			if (JOptionPane.showConfirmDialog(this, "Save current contents?", TITLE, JOptionPane.YES_NO_OPTION) == JOptionPane.YES_OPTION)
				fileSave(false);
		}
	}

	@Override
	public void windowClosing(WindowEvent arg0) {
		if (!MapEdit.app.getMap().isNoData()) {
			if (JOptionPane.showConfirmDialog(this, "Save current contents?", TITLE, JOptionPane.YES_NO_OPTION) == JOptionPane.YES_OPTION)
				fileSave(false);
		}
	}

	@Override
	public void windowDeactivated(WindowEvent arg0) {
		// Do Nothing
	}

	@Override
	public void windowDeiconified(WindowEvent arg0) {
		// Do Nothing
	}

	@Override
	public void windowIconified(WindowEvent arg0) {
		// Do Nothing
	}

	@Override
	public void windowOpened(WindowEvent arg0) {
		// Do Nothing
	}

	/**
	 * Opens a file
	 */
	public void fileOpen() {
		fileOpen(null);
	}

	public void fileOpen(String path) {
		String setupFile;
	    RefObject<String> refSetupFile = new RefObject<String>("") ;
	    String newFile;
	    boolean noSetupFile;

	    // Confirm user whether to delete current data
	    if (!MapEdit.app.getMap().isNoData())
	    {
	        if (JOptionPane.showConfirmDialog(this, "Discard your edits?",TITLE, JOptionPane.YES_NO_OPTION, JOptionPane.QUESTION_MESSAGE) != JOptionPane.YES_OPTION)
	            return;
	    }

	    // Gets file path
	    MapEdit.app.getSetupFile(refSetupFile);
	    setupFile = refSetupFile.value;
	    if (setupFile.isEmpty()) {
	        if (path == null)
	        	setupFile = new File(".").getAbsolutePath();
	        else
	            setupFile = path;
	        setupFile += "/";
	        setupFile += App.APP_DEFAULTFILE;
	    }

	    JFileChooser fileChooser = new JFileChooser();
	    fileChooser.setSelectedFile(new File(setupFile));

		// Makes filters
	    FileNameExtensionFilter mieFillter = new FileNameExtensionFilter("Config file (" + App.APP_DEFAULTFILE_ALL + ")", "mie");
	    FileFilter mapPosFilter = new FileFilter() {
			@Override
			public boolean accept(File file){
				if(file.isDirectory()){
					return true;
				}
				return file.getName().equals(App.APP_MAPPOSFILE) ? true :false;
			}
			@Override
			public String getDescription(){
				return "Intersection position file (" + App.APP_MAPPOSFILE + ")";
			}
		};
		FileFilter allFileFilter = new FileFilter() {
			@Override
			public boolean accept(File file){
				return true;
			}
			@Override
			public String getDescription(){
				return "All files (*.*)";
			}
		};

		// Sets filters
		fileChooser.setAcceptAllFileFilterUsed(false);
	    fileChooser.addChoosableFileFilter(mieFillter);
	    fileChooser.addChoosableFileFilter(mapPosFilter);
	    fileChooser.addChoosableFileFilter(allFileFilter);
	    fileChooser.setFileFilter(mieFillter);

	    if (fileChooser.showOpenDialog(this) != JFileChooser.APPROVE_OPTION){
	    	return;
	    }
	    File file = fileChooser.getSelectedFile();

	    newFile = file.getAbsolutePath();
	    if (newFile.equals(""))
	        return;
	    if ((file.getName().equals(App.APP_MAPPOSFILE)))
	    {
	        noSetupFile = true;
	        setupFile = file.getParentFile().getAbsolutePath() + "/" + App.APP_DEFAULTFILE;
	    }
	    else
	    {
	        noSetupFile = false;
	        setupFile = newFile;
	    }

	    fileOpen (setupFile, noSetupFile);
	}

	protected void fileOpen (String setupFile, boolean noSetupFile) {
	    // If file reading fail and not to be canceled, clears all data.
	    FileAccess fileAccess = new FileAccess();
	    fileAccess.init(this, setupFile);

	    RefObject<Boolean> cancel = new RefObject<Boolean>(false);
	    if (!fileAccess.read(cancel, noSetupFile))
	    {
	        if (!cancel.value)
	        {
	            MapEdit.app.getMap().deleteAll();
	            MapEdit.app.setDefault();
	            MapEdit.app.getMapFrame().repaintAll(false, true);
	            setTitle();
	            OperationManager.getInstance().clear();
	        }
	    }

	    // If file reading successes, repaint UI.
	    else
	    {
	        if (_editMode != EditMode.large && MapEdit.app.getMap().getIntsecNum() >= 1000) {
	            MapEdit.app.getMapFrame().setVisible(false);
	            StringBuilder message = new StringBuilder();
	            message.append("There are ").append(MapEdit.app.getMap().getIntsecNum())
	                   .append(" intersections, - change simple view mode.");
	            JOptionPane.showMessageDialog(this, tr(message.toString()), tr(TITLE), JOptionPane.INFORMATION_MESSAGE);

	            setEditMode(EditMode.large);
	            MapEdit.app.getMapFrame().setVisible(true);
	        }

	        if (MapEdit.app.getBackImage())
	        {
	    	    RefObject<String> backFile = new RefObject<String>("");
	    	    boolean backFileOk;

	    	    MapEdit.app.getBackFile(backFile);
	            if (!MapEdit.app.getMapFrame().loadBackImage(backFile.value, setupFile))
	            {
	                backFileOk = false;
	                JOptionPane.showMessageDialog(this, "Cannot load image file.", TITLE, JOptionPane.ERROR_MESSAGE);
	                if (MapEdit.app.backFileDialog(this, backFile))
	                {
	                    if (!MapEdit.app.getMapFrame().loadBackImage(backFile.value, setupFile))
	                    	JOptionPane.showMessageDialog(this, "Cannot load image file.", TITLE, JOptionPane.ERROR_MESSAGE);
	                    else
	                        backFileOk = true;
	                }
	                if (backFileOk)
	                    MapEdit.app.setBackFile(backFile.value);
	                else
	                    MapEdit.app.setBackImage(false);
	            }
	        }
	        MapEdit.app.setSetupFile(setupFile);
	        MapEdit.app.getMapFrame().repaintAll(true, true);
	        setTitle();
	        OperationManager.getInstance().clear();
	    }
	}

	public void fileImportOSM() {
		OSMFileImportDialog dialog = new OSMFileImportDialog(this);
		if(dialog.exec() == Dialog.DialogCode.Accepted){
			OSM2MapEditSetup setup = dialog.getSetup();

			try {
				OSMImporter importer = OSMImporter.getInstance();
				boolean setupFileWriteSuceeded = importer.writeSettingFile(setup, this);
				if (setupFileWriteSuceeded) {
					ProcessBuilder builder = importer.createProcessBuilder(setup);

					OSMImportProgressDialog progressDialog = new OSMImportProgressDialog (this);
					ProcessProgressWorker worker = new ProcessProgressWorker (builder, progressDialog);
					worker.execute();
					progressDialog.setVisible(true);

					if (progressDialog.getStatus() == ProcessProgressObserver.Status.SUCCEEDED) {
				        String setupFile = setup.getOutputDirectory() + "/" + App.APP_DEFAULTFILE;
						fileOpen (setupFile, true);
					}
				}
			} catch (Exception e) {
				showErrorMessageDialog (e.toString());
			}
		}else{
			// do nothing
			//System.out.println("Rejected");
		}
	}

	protected void showErrorMessageDialog (String msg) {
		JTextArea msgArea = new JTextArea (msg);
		msgArea.setEditable(false);
		JScrollPane scroll = new JScrollPane (msgArea, JScrollPane.VERTICAL_SCROLLBAR_AS_NEEDED, JScrollPane.HORIZONTAL_SCROLLBAR_AS_NEEDED);

		JOptionPane.showMessageDialog(this,  scroll, ResourceManager.getInstance().getString ("MainWindow.erroMessageDialog.title"), JOptionPane.ERROR_MESSAGE);
	}


	/**
	 * Initializes this window
	 */
	public void init() {
		_lane2 = true;
		on_actionLane2_triggered();
		setEditMode(EditMode.select);
		setTitle();
	}

	/**
	 * Gets edit mode
	 * @return
	 */
	public EditMode getEditMode() {
		return _editMode;
	}

	/**
	 * Sets edit mode
	 * @param em
	 */
	public void setEditMode(EditMode em) {
		_editMode = em;

		_selectMenuItem.setSelected(_editMode == EditMode.select);
		_selectContextMenuItem.setSelected(_editMode == EditMode.select);
		_selectButton.setSelected(_editMode == EditMode.select);

		_simpleViewMenuItem.setSelected(_editMode == EditMode.large);
		_simpleViewButton.setSelected(_editMode == EditMode.large);

		_intersectionMenuItem.setSelected(_editMode == EditMode.intsec);
		_intersectionContextMenuItem.setSelected(_editMode == EditMode.intsec);
		_intersectionButton.setSelected(_editMode == EditMode.intsec);

		_sectionMenuItem.setSelected(_editMode == EditMode.road);
		_sectionContextMenuItem.setSelected(_editMode == EditMode.road);
		_sectionButton.setSelected(_editMode == EditMode.road);

		_replaceSectionMenuItem.setSelected(_editMode == EditMode.roadRepl);
		_replaceSectionContextMenuItem.setSelected(_editMode == EditMode.roadRepl);
		_replaceSectionButton.setSelected(_editMode == EditMode.roadRepl);

		_section1LaneMenuItem.setEnabled(_editMode == EditMode.road);
		_section1LaneContextMenuItem.setEnabled(_editMode == EditMode.road);
		_section1LaneButton.setEnabled(_editMode == EditMode.road);

		_section2LanesMenuItem.setEnabled(_editMode == EditMode.road);
		_section2LanesContextMenuItem.setEnabled(_editMode == EditMode.road);
		_section2LanesButton.setEnabled(_editMode == EditMode.road);

		MapEdit.app.getMapFrame().changeEditMode();
	};

	/**
	 * Checks to and from lane (1+1, new road)
	 * @return
	 */
	public Boolean isLane2() {
		// qDebug("MainWindow.isLane2 %d", _lane2);
		return _lane2;
	}

	/**
	 * [File]-[New] menu item handling
	 */
    private void on_actionFileNew_triggered() {
        if (!MapEdit.app.getMap().isNoData()) {
            if (JOptionPane.showConfirmDialog(this, "Discard your edits?",TITLE, JOptionPane.YES_NO_OPTION, JOptionPane.QUESTION_MESSAGE) != JOptionPane.YES_OPTION)
            	return;
        }
        MapEdit.app.getMap().deleteAll();
        MapEdit.app.setDefault();
        MapEdit.app.getMapFrame().repaintAll(false, true);
        setTitle();
        OperationManager.getInstance().clear();
    }

    /**
     * [File]-[Open] menu item handling
     */
    private void on_actionFileOpen_triggered() {
    	fileOpen();
    }

    /**
     * [File]-[Import OSM] menu item handling
     */
    private void on_actionFileImportOSM_triggered() {
    	fileImportOSM();
    }

    /**
     * [File]-[Save] menu item handling
     */
    private void on_actionFileSave_triggered() {
    	fileSave(false);
    }

    /**
     * [File]-[Save as] menu item handling
     */
    private void on_actionFileSaveAs_triggered() {
    	fileSave(true);
    }

    /**
     * [File]-[Setting] menu item handling
     */
    private void on_actionFileOption_triggered()
    {
        SetupDialog sd = new SetupDialog(this);
        sd.init();
        if (sd.exec() == Dialog.DialogCode.Accepted)
            MapEdit.app.getMapFrame().repaintAll();
    }

    /**
     * [File]-[Test Data] menu item handling
     */
    private void on_actionFileTestData_triggered()
    {
        if (!MapEdit.app.getMap().isNoData())
        {
        	if (JOptionPane.showConfirmDialog(this, "Discard your edits?",TITLE, JOptionPane.YES_NO_OPTION, JOptionPane.QUESTION_MESSAGE) != JOptionPane.YES_OPTION)
                return;
        }
        TestDataDialog tdd = new TestDataDialog(this);
        tdd.init();
        if (tdd.exec() != Dialog.DialogCode.Accepted)
            return;
        setTitle();
        OperationManager.getInstance().clear();
    }

    /**
     * [Help]-[About MapEditor] menu item handling
     */
	private void on_actionAbout_triggered() {
		JOptionPane.showMessageDialog(this, tr(ABOUT), tr("About MapEditor"), JOptionPane.INFORMATION_MESSAGE, APP_ICON);
	}

	/**
     * [File]-[Quit] menu item handling
     */
	private void on_actionExit_triggered() {
		setVisible(false);
		dispose();
	}

	/**
	 * [Edit]-[Undo] menu item handling
	 */
	private void on_actionUndo_triggered() {
		OperationManager operationManager = OperationManager.getInstance();
		operationManager.undo();
		MapEdit.app.getMapFrame().repaintAll(true, false);
	}

	/**
	 * [Edit]-[Redo] menu item handling
	 */
	private void on_actionRedo_triggered() {
		OperationManager operationManager = OperationManager.getInstance();
		operationManager.redo();
		MapEdit.app.getMapFrame().repaintAll(true, false);
	}

	/**
	 * [Edit]-[Select] menu item handling
	 */
	private void on_actionSelect_triggered() {
		setEditMode(EditMode.select);
		MapEdit.app.getMapFrame().repaintAll();
	}

	/**
	 * [Edit]-[Simple view] menu item handling
	 */
	private void on_actionLarge_triggered() {
		setEditMode(EditMode.large);
		MapEdit.app.getMapFrame().repaintAll();
	}

	/**
	 * [Edit]-[Intersection] menu item handling
	 */
	private void on_actionIntsec_triggered() {
		setEditMode(EditMode.intsec);
		MapEdit.app.getMapFrame().repaintAll();
	}

	/**
	 * [Edit]-[Section] menu item handling
	 */
	private void on_actionRoad_triggered() {
		setEditMode(EditMode.road);
		MapEdit.app.getMapFrame().repaintAll();
	}

	/**
	 * [Edit]-[Replace section] menu item handling
	 */
	private void on_actionRoadRepl_triggered() {
		setEditMode(EditMode.roadRepl);
		MapEdit.app.getMapFrame().repaintAll();
	}

	/**
	 * [Edit]-[Section[1 lane each way]] menu item handling
	 */
	private void on_actionLane2_triggered() {
        _lane2 = true;
        _section1LaneMenuItem.setSelected(true);
		_section1LaneContextMenuItem.setSelected(true);
		_section1LaneButton.setSelected(true);
        _section2LanesMenuItem.setSelected(false);
		_section2LanesContextMenuItem.setSelected(false);
		_section2LanesButton.setSelected(false);
	}

	/**
	 * [Edit]-[Section[2 lanes each way]] menu item handling
	 */
	private void on_actionLane4_triggered() {
        _lane2 = false;
        _section1LaneMenuItem.setSelected(false);
		_section1LaneContextMenuItem.setSelected(false);
		_section1LaneButton.setSelected(false);
        _section2LanesMenuItem.setSelected(true);
		_section2LanesContextMenuItem.setSelected(true);
		_section2LanesButton.setSelected(true);
	}

	/**
	 * [Edit]-[Zoom in] menu item handling
	 */
	private void on_actionZoomOut_triggered() {
		MapEdit.app.getMapFrame().zoomInOut(-1);
	}

	/**
	 * [Edit]-[Zoom out] menu item handling
	 */
	private void on_actionZoomIn_triggered() {
		MapEdit.app.getMapFrame().zoomInOut(1);
	}

	/**
	 * [Edit]-[Jump to intersection] menu item handling
	 */
    private void on_actionDirJump_triggered()
    {
    	Object value = JOptionPane.showInputDialog(this, "Intersection ID", "Jump to intersection", JOptionPane.PLAIN_MESSAGE, null, null, "0");
        if(value == null)
        	return;

        int id = -1;
        try{
        	id = Integer.parseInt((String)value);
        }catch (Exception e){
        	return;
        }
        if (id >= 0) {
            MapFrame mapFrame = MapEdit.app.getMapFrame();
            Intsec intsec = MapEdit.app.getMap().getIntsec(id);
            if (intsec != null) {
                mapFrame.changeShowSelect(id, Map.MAP_NOID, Map.MAP_NOID);
                int viewX = mapFrame.getViewX(intsec.getMapPosX()) -
                            mapFrame.getWidth() / 2;
                int viewY = mapFrame.getViewY(intsec.getMapPosY()) +
                            mapFrame.getHeight() / 2;
                MapEdit.app.setViewMap(mapFrame.getMapX(viewX), mapFrame.getMapY(viewY));
                MapEdit.app.getMapFrame().repaintAll();
            }
        }
    }

	/**
	 * [Info]-[Roadmap info] menu item handling
	 */
    private void on_actionAllInfo_triggered()
    {
    	int                 intsecAll, intsecOD, errorIntsec, roadAll, errorRoad;
        Map                 pMap = MapEdit.app.getMap();
        StringBuilder       ss = new StringBuilder();
        RefObject<Iterator<Integer>> imi = new RefObject<Iterator<Integer>>(null);
        Intsec              pIntsec;
        RefObject<Iterator<Integer>> rmi = new RefObject<Iterator<Integer>>(null);
        Road                pRoad;

        intsecAll = intsecOD = errorIntsec = roadAll = errorRoad = 0;

        pIntsec = pMap.nextIntsec(imi, true);
        while (pIntsec != null)
        {
            if (pIntsec.checkError())
                errorIntsec++;
            if (pIntsec.getRoadNum() == 1)
                intsecOD++;
            intsecAll++;
            pIntsec = pMap.nextIntsec(imi);
        }
        pRoad = pMap.nextRoad(rmi, true);
        while (pRoad != null)
        {
            if (pRoad.checkError())
                errorRoad++;
            roadAll++;
            pRoad = pMap.nextRoad(rmi);
        }

        ss.append("Intersections: ").append(intsecAll).append(" ODNodes: ").append(intsecOD)
          .append(" Error intersections: ").append(errorIntsec).append(System.lineSeparator())
          .append("Sections: ").append(roadAll).append(" Error sections: ").append(errorRoad);
        JOptionPane.showMessageDialog(this, ss.toString(), "Roadmap info", JOptionPane.INFORMATION_MESSAGE);
    }

    /**
	 * Sets title with reading file name
	 */
	private void setTitle() {
		RefObject<String> setupFile = new RefObject<String>("");
		StringBuilder title = new StringBuilder();

		MapEdit.app.getSetupFile(setupFile);
		if (setupFile.value.isEmpty())
			setTitle(tr(MAINTITLE));
		else {
			title.append(MAINTITLE).append(" - ").append(setupFile.value);
			setTitle(tr(title.toString()));
		}
	}

	/**
	 * Saves (new or exisiting) file
	 * @param saveAs
	 */
	private void fileSave(boolean saveAs) {
		String setupFile;
        RefObject<String> refSetupFile = new RefObject<String>("");
        //StringBuilder filter = new StringBuilder();
        String newFile;
        FileAccess fileAccess = new FileAccess();

        // There is no data
        if (MapEdit.app.getMap().isNoData())
        {
        	if (JOptionPane.showConfirmDialog(this, "There are no data, save current contents?",TITLE, JOptionPane.YES_NO_OPTION, JOptionPane.QUESTION_MESSAGE) != JOptionPane.YES_OPTION)
                return;
        }

        // Gets file path
        MapEdit.app.getSetupFile(refSetupFile);
        setupFile = refSetupFile.value;
        if (setupFile.isEmpty())
        {
            saveAs = true;
            setupFile = new File(".").getAbsolutePath() + "/" + App.APP_DEFAULTFILE;
        }
        if (saveAs)
        {
    	    JFileChooser fileChooser = new JFileChooser();
    	    fileChooser.setSelectedFile(new File(setupFile));

    		// make filters
    	    FileNameExtensionFilter mieFillter = new FileNameExtensionFilter("Config file (" + App.APP_DEFAULTFILE_ALL + ")", "mie");
    		FileFilter allFileFilter = new FileFilter() {
    			@Override
				public boolean accept(File file){
    				return true;
    			}
    			@Override
				public String getDescription(){
    				return "All files (*.*)";
    			}
    		};

    		// set filters
    		fileChooser.setAcceptAllFileFilterUsed(false);
    	    fileChooser.addChoosableFileFilter(mieFillter);
    	    fileChooser.addChoosableFileFilter(allFileFilter);
    	    fileChooser.setFileFilter(mieFillter);

    	    if (fileChooser.showSaveDialog(this) != JFileChooser.APPROVE_OPTION){
    	    	return;
    	    }
    	    File file = fileChooser.getSelectedFile();

    	    newFile = file.getAbsolutePath();
            if (newFile.isEmpty())
                return;
            setupFile = newFile;
        }
        // qDebug("MainWindow.fileSave '%s'", setupFile.c_str());

        // Writes a file
        fileAccess.init(this, setupFile);
        if (fileAccess.write())
        {
            MapEdit.app.setSetupFile(setupFile);
            setTitle();
        }
	}

	public void setCentralWidget(JPanel w){
		w.setComponentPopupMenu(_contextMenu);
		getContentPane().add(w);
	}

	public void setStatusBar(String status) {
		class SetStatusBarTask implements Task {
			protected MainWindow target;
			protected String status;
			protected String prevStatus;
			protected SetStatusBarTask (MainWindow target, String status) {
				this.target = target;
				this.status = status;
			}
			public void redo() {
				this.prevStatus = this.target._statusBar.getText();
				this.target._statusBar.setText(this.status);
			}
			public void undo() {
				this.target._statusBar.setText(this.prevStatus);
			}
		};
		Task task = new SetStatusBarTask (this, status);
		task.redo();
		OperationManager.getInstance().addTask(task);
	}

	// TODO A wrapper function that imitates Qt-Linguist tr(). It should be
	// implemented with ResourceBundle.
	public static String tr(String source) {
		return source;
	}

	public void enableUndoMenuItem(boolean b) {
		_undoMenuItem.setEnabled(b);
	}

	public void enableRedoMenuItem(boolean b) {
		_redoMenuItem.setEnabled(b);
	}
}
