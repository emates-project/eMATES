package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.Window;
import java.io.File;
import java.io.IOException;
import java.util.ArrayList;

import javax.swing.JFileChooser;
import javax.swing.filechooser.FileFilter;
import javax.swing.filechooser.FileNameExtensionFilter;

//Application
public class App {
	public static final String APP_DEFAULTFILE = "mapEditor.mie"; // File name
	public static final String APP_DEFAULTFILE_ALL = "*.mie";
	public static final String APP_MAPPOSFILE = "mapPosition.txt";
	public static final String APP_NETWORKFILE = "network.txt";
	public static final String APP_ERRORFILE = "mapEditorError.txt";
	public static final String APP_INTSEC_DIRECTORY = "intersection";
	public static final int APP_MAGNI_MAX = 100; // Maximum ratio
	public static final double APP_MAGNI_MIN = 0.0001;
	public static final int APP_POS_MAX = 1000000000; // Maximum position
	public static final int APP_POS_MIN = -1000000000; // Minimum position

	private MainWindow _pMainWindow; // Core object
	private MapFrame _pMapFrame;
	private Map _pMap;
	private String _setupFile; // Configuration file
	private double _viewMapX, _viewMapY; // Displayed map position (lower-left, m)
	private double _viewMagni; // Display magnification (Displayed/map, m/pixel)
	private boolean _clearView; // Enable transparent display or not
	private boolean _showId; // Show ID or not
	private boolean _backImage; // There is background image or not
	private String _backFile; // Background image file
	private double _backMapX, _backMapY; // Background position (lower-left, m)
	private double _backMagni; // Background magnification (map/Background, pixel/m)
	private ShMem _shMem = new ShMem(); // Shared memory Object

	public App()
	{
		_pMainWindow = null;
		_pMapFrame = null;
		_pMap = null;
		setDefault();
	}

	/**
	 * Initializes this object.
	 * @param pmw
	 * @param pmf
	 * @param pm
	 */
	public void init(MainWindow pmw, MapFrame pmf, Map pm)
	{
		_pMainWindow = pmw;
		_pMapFrame = pmf;
		_pMap = pm;
	}

	/**
	 * Sets default values to this object
	 */
	public void setDefault()
	{
		_setupFile = "";
		_viewMapX = _viewMapY = 0.0;
		_viewMagni = 1.0;
		_clearView = false;
		_showId = true;
		_backImage = false;
		_backFile = "";
		_backMapX = _backMapY = 0.0;
		_backMagni = 1.0;
	}

	// Replace document settings only. Keep references to the running editor.
	void applySettings(App settings) {
		_setupFile = settings._setupFile;
		setViewMap(settings._viewMapX, settings._viewMapY);
		setViewMagni(settings._viewMagni);
		setClearVivew(settings._clearView);
		setShowId(settings._showId);
		setBackImage(settings._backImage);
		setBackFile(settings._backFile);
		setBackMap(settings._backMapX, settings._backMapY);
		setBackMagni(settings._backMagni);
	}

	/**
	 * Gets core object
	 * @return
	 */
	public MainWindow getMainWindow() {
		return _pMainWindow;
	}

	public MapFrame getMapFrame() {
		return _pMapFrame;
	}

	public Map getMap() {
		return _pMap;
	}

	/**
	 * Sets common information file
	 * @param pSetupFile
	 */
	public void setSetupFile(String pSetupFile)
	{
		_setupFile = pSetupFile;
	}
	/**
	 * Gets common information file
	 * @param pSetupFile
	 */
	public void getSetupFile(RefObject<String> pSetupFile) {
		pSetupFile.value = _setupFile;
	}

	public void setViewMap(double x, double y) {
		_viewMapX = x;
		_viewMapY = y;
	}

	public double getViewMapX() {
		return _viewMapX;
	}

	public double getViewMapY() {
		return _viewMapY;
	}

	public void setViewMagni(double magni) {
		_viewMagni = magni;
	}

	public double getViewMagni() {
		return _viewMagni;
	}

	public void setClearVivew(boolean cv) {
		_clearView = cv;
	}

	public boolean getClearView() {
		return _clearView;
	}

	public void setShowId(boolean si) {
		_showId = si;
	}

	public boolean getShowId() {
		return _showId;
	}

	public void setBackImage(boolean bi) {
		_backImage = bi;
	}

	public boolean getBackImage() {
		return _backImage;
	}

	public void setBackFile(String pBackFile) {
		_backFile = pBackFile;
	}

	public void getBackFile(RefObject<String> pBackFile) {
		pBackFile.value = _backFile;
	}

	public void setBackMap(double x, double y) {
		_backMapX = x;
		_backMapY = y;
	}

	public double getBackMapX() {
		return _backMapX;
	}

	public double getBackMapY() {
		return _backMapY;
	}

	public void setBackMagni(double magni) {
		_backMagni = magni;
	}

	public double getBackMagni() {
		return _backMagni;
	}

	public ShMem shMem() {
		return _shMem;
	}

	/**
	 * Shows background image file dialog and gets background image file path.
	 * @param pParent
	 * @param pBackFile
	 * @return
	 */
	public boolean backFileDialog(Window pParent, RefObject<String> pBackFile) {
		FileFilter filter = new FileNameExtensionFilter("Image files  (*.bmp *.gif *.jpg *.jpeg *.png *.pbm *.pgm *.ppm *.tiff *.xbm *.xpm  *.BMP *.GIF *.JPG *.JPEG *.PNG *.PBM *.PGM *.PPM *.TIFF *.XBM *.XPM)", "bmp", "gif", "jpg", "jpeg", "png", "pbm", "pgm", "ppm", "tiff", "xbm", "xpm ", "BMP", "GIF",
				"JPG", "JPEG", "PNG", "PBM", "PGM", "PPM", "TIFF", "XBM", "XPM");

		JFileChooser filechooser = new JFileChooser();
		filechooser.addChoosableFileFilter(filter);
		filechooser.setDialogTitle("Background image file");
		filechooser.setCurrentDirectory(new File(pBackFile.value));
		int selected = filechooser.showOpenDialog(pParent);
		if (selected != JFileChooser.APPROVE_OPTION) {
			return false;
		}
		File file = filechooser.getSelectedFile();
		pBackFile.value = file.getPath();
		return true;
	}
	
	/**
	 * Measures a distance of a line and a point. If the distance is less than specified minimum value, return true.
	 * @param lineX1
	 * @param lineY1
	 * @param lineX2
	 * @param lineY2
	 * @param pointX
	 * @param pointY
	 * @param minDistance
	 * @param pDistance
	 * @return
	 */
	public boolean measureLinePoint(int lineX1, int lineY1, int lineX2, int lineY2, int pointX, int pointY, int minDistance, RefObject<Double> pDistance) {
		int lineMinX, lineMinY, lineMaxX, lineMaxY;
		double a, b, c, distance;

		// Check whether this is an out of range case for performance.
		// qDebug("App::measureLinePoint (%d, %d)-(%d, %d), (%d, %d)", lineX1,
		// lineY1, lineX2, lineY2, pointX, pointY);
		if (lineX1 < lineX2) {
			lineMinX = lineX1 - minDistance;
			lineMaxX = lineX2 + minDistance;
		} else {
			lineMinX = lineX2 - minDistance;
			lineMaxX = lineX1 + minDistance;
		}
		if (lineY1 < lineY2) {
			lineMinY = lineY1 - minDistance;
			lineMaxY = lineY2 + minDistance;
		} else {
			lineMinY = lineY2 - minDistance;
			lineMaxY = lineY1 + minDistance;
		}
		if (lineMinX > pointX || lineMaxX < pointX || lineMinY > pointY || lineMaxY < pointY)
			return false;

		// ax + by + c = 0
		a = lineY2 - lineY1;
		b = lineX1 - lineX2;
		c = (double) lineX2 * lineY1 - (double) lineX1 * lineY2;
		distance = Math.abs(a * pointX + b * pointY + c) / Math.sqrt(a * a + b * b);
		// qDebug("App::measureLinePoint distance %f(%d)", distance, minDistance);
		if (distance > minDistance)
			return false;
		pDistance.value = distance;
		return true;
	}

	/**
	 * Configuration editor
	 * @param intsecId
	 */
	public void configEditor(int intsecId) {
		// If intersection id is negative value, it indicates whole.
		// config_editor [-p <path> [-i <intersection ID>]]. (Path does not include EOL)
		ArrayList<String> command = new ArrayList<String>();
		if (System.getProperty("os.name").toLowerCase().equals("windows")) {
			command.add("config_editor.exe");
		} else {
			command.add("./config_editor");
		}

		if (!_setupFile.equals("")) {
			File file = new File(_setupFile);
			command.add("-p");
			command.add("\"" + file.getPath() + "\"");
			if (intsecId >= 0) {
				command.add("-i");
				command.add(String.valueOf(intsecId));
			}
		}

		ProcessBuilder pb = new ProcessBuilder(command);
		try {
			pb.start();
		} catch (IOException e) {
			e.printStackTrace();
		}
	}
}
