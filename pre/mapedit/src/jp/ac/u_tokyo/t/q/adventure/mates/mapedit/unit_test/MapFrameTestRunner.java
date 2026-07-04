package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import javax.swing.JFrame;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.FileAccess;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MainWindow;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapFrame;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.RefObject;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapEdit;

public class MapFrameTestRunner {
	public static void main(String[] args) {
		//test();
		//testWithMainWindow();
		testWithMainWindowAndFileAccess();
	}
	
	public static void test(){
		JFrame window = new JFrame();
		window.setDefaultCloseOperation(JFrame.EXIT_ON_CLOSE);

		MainWindow mainWindow = new MainWindow(null);
		mainWindow.init();
		MapFrame mapFrame = new MapFrame();
		Map map = new Map();
		map.init();
		
		MapEdit.app.init(mainWindow, mapFrame, map);

		// Make Intesec 0->1->2
		Intsec pIntsec;
		pIntsec = MapEdit.app.getMap().createIntsec(0);
		pIntsec.setMapPos(0, 0, 0);

		pIntsec = MapEdit.app.getMap().createIntsec(1);
		pIntsec.setMapPos(150, 150, 0);
		
		pIntsec = MapEdit.app.getMap().createIntsec(2);
		pIntsec.setMapPos(150, 350, 0);
		
		// Connect Intesec 0->1->2
		RefObject<Boolean> bAlready = new RefObject<Boolean>(false);
		MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(0),
				MapEdit.app.getMap().getIntsec(1),
                bAlready);

		MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(1),
				MapEdit.app.getMap().getIntsec(2),
                bAlready);

		// Load background image
		mapFrame.loadBackImage("grid.png", "UnitTestData/data1/mapEditor.mie");
		MapEdit.app.setBackImage(true);		
		mapFrame.setVisible(true);
		
		//mainWindow.add(mapFrame);
		window.getContentPane().add(mapFrame);
		window.setSize(600, 400);
		window.setLocationRelativeTo(null);
		window.setVisible(true);
		window.repaint();
	}
	
	public static void testWithMainWindow(){
		JFrame window = new JFrame();
		window.setDefaultCloseOperation(JFrame.EXIT_ON_CLOSE);

		MainWindow mainWindow = new MainWindow(null);
		mainWindow.init();
		MapFrame mapFrame = new MapFrame();
		Map map = new Map();
		map.init();
		
		MapEdit.app.init(mainWindow, mapFrame, map);

		// Make Intesec 0->1->2
		Intsec pIntsec;
		pIntsec = MapEdit.app.getMap().createIntsec(0);
		pIntsec.setMapPos(0, 0, 0);

		pIntsec = MapEdit.app.getMap().createIntsec(1);
		pIntsec.setMapPos(150, 150, 0);
		
		pIntsec = MapEdit.app.getMap().createIntsec(2);
		pIntsec.setMapPos(150, 350, 0);
		
		// Connect Intesec 0->1->2
		RefObject<Boolean> bAlready = new RefObject<Boolean>(false);
		MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(0),
				MapEdit.app.getMap().getIntsec(1),
                bAlready);

		MapEdit.app.getMap().createRoad(
				MapEdit.app.getMap().getIntsec(1),
				MapEdit.app.getMap().getIntsec(2),
                bAlready);

		// Load background image
		mapFrame.loadBackImage("grid.png", "UnitTestData/data1/mapEditor.mie");
		MapEdit.app.setBackImage(true);		
		mapFrame.setVisible(true);
		
		//mainWindow.add(mapFrame);
		mainWindow.getContentPane().add(mapFrame);
		mainWindow.setLocationRelativeTo(null);
		mainWindow.repaint();
		mainWindow.setVisible(true);
	}
	
	public static void testWithMainWindowAndFileAccess(){
		MainWindow mainWindow = new MainWindow(null);
		MapFrame mapFrame = new MapFrame();
		Map map = new Map();
		MapEdit.app.init(mainWindow, mapFrame, map);
		mainWindow.setCentralWidget(mapFrame);
		mainWindow.init();
		map.init();
		
		String mieFileIn = "UnitTestData/data1/mapEditor.mie";
		FileAccess fileAccess = new FileAccess();
	    fileAccess.init(null, mieFileIn);

	    boolean noSetupFile = false;
	    RefObject<Boolean> isCanceled = new RefObject<Boolean>(false);
	    fileAccess.read(isCanceled, noSetupFile);

		// Load background image
		RefObject<String> backFile = new RefObject<String>("");
		MapEdit.app.getBackFile(backFile);
		mapFrame.loadBackImage(backFile.value, mieFileIn);
		MapEdit.app.setBackImage(true);
		mapFrame.setVisible(true);
		
		//mainWindow.setEditMode(EditMode.select);
		
		mainWindow.getContentPane().add(mapFrame);
		mainWindow.setLocationRelativeTo(null);
		mainWindow.repaint();
		mainWindow.setVisible(true);
	}
}
