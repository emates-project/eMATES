package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import static org.junit.Assert.*;

import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.Arrays;
import java.util.Collection;

import org.junit.BeforeClass;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.Parameterized;
import org.junit.runners.Parameterized.Parameters;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.FileAccess;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.IntsecShape;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MainWindow;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapEdit;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapFrame;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.RefObject;

@RunWith(Parameterized.class)
public class FileAccessTest {
	private static final String TEST_OUT_DIR = "testOut";
	private static final String VALID_OUT_DIR = "validOut";
	
	@Parameters
	public static Collection<Object[]> data() {
	    String os = "linux";
	    String osName = System.getProperty("os.name");
	    if(osName!=null && osName.startsWith("Windows")) {
	    	os = "windows";
	    }
		
        return Arrays.asList(new Object[][] {
                 { "UnitTestData/data1/mapEditor.mie", "UnitTestData/" + VALID_OUT_DIR + "/" + os + "/mieExists/data1/mapEditor.mie", true, TEST_OUT_DIR + "/mieExists/data1/mapEditor.mie"},
                 { "UnitTestData/data2/mapEditor.mie", "UnitTestData/" + VALID_OUT_DIR + "/" + os + "/mieExists/data2/mapEditor.mie", true, TEST_OUT_DIR + "/mieExists/data2/mapEditor.mie"},
                 { "UnitTestData/data3/mapEditor.mie", "UnitTestData/" + VALID_OUT_DIR + "/" + os + "/mieExists/data3/mapEditor.mie", true, TEST_OUT_DIR + "/mieExists/data3/mapEditor.mie"},
                 { "UnitTestData/data4/mapEditor.mie", "UnitTestData/" + VALID_OUT_DIR + "/" + os + "/mieExists/data4/mapEditor.mie", true, TEST_OUT_DIR + "/mieExists/data4/mapEditor.mie"},
                 { "UnitTestData/data1/mapEditor.mie", "UnitTestData/" + VALID_OUT_DIR + "/" + os + "/noMie/data1/mapEditor.mie", false, TEST_OUT_DIR + "/noMie/data1/mapEditor.mie"},
                 { "UnitTestData/data2/mapEditor.mie", "UnitTestData/" + VALID_OUT_DIR + "/" + os + "/noMie/data2/mapEditor.mie", false, TEST_OUT_DIR + "/noMie/data2/mapEditor.mie"},
                 { "UnitTestData/data3/mapEditor.mie", "UnitTestData/" + VALID_OUT_DIR + "/" + os + "/noMie/data3/mapEditor.mie", false, TEST_OUT_DIR + "/noMie/data3/mapEditor.mie"}
		});
    }
	
    private String _mieFileIn;
    private String _mieFileValidOut;
    private boolean _existsSetupFle;
    private String _mieFileOut;
    
    public FileAccessTest(String mieFileIn, String mieFileValidOut, boolean existsSetupFle, String mieFileOut) {
        _mieFileIn= mieFileIn;
        _mieFileValidOut = mieFileValidOut;
        _existsSetupFle= existsSetupFle;
        _mieFileOut = mieFileOut;
    }

    static void DeleteDirectoryRecursively(File file) {
        File[] contents = file.listFiles();
        if (contents != null) {
            for (File f : contents) {
            	DeleteDirectoryRecursively(f);
            }
        }
        file.delete();
    }
    
    static boolean IsSameFileContents(String pathA, String pathB){
	    boolean isSame = false;
    	try {
			byte[] fileA = Files.readAllBytes(Paths.get(pathA));
			byte[] fileB = Files.readAllBytes(Paths.get(pathB));
			isSame = Arrays.equals(fileA, fileB);
		} catch (IOException e) {
			return false;
		}
    	return isSame;
    }
    
    @BeforeClass
    public static void setUpClass() {
    	// Delete directory for test output data.
    	File testOutDir = new File(TEST_OUT_DIR);
    	if(testOutDir.exists()){
    		DeleteDirectoryRecursively(testOutDir);
    	}
    }

	@Test
	public void testInit() {
		try{
			FileAccess fileAccess = new FileAccess();
			fileAccess.init(null, _mieFileIn);
		}catch(Exception e){
			fail();
		}
	}

	@Test
	public void testRead() {
		MapFrame mapFrame = new MapFrame();
		Map map = new Map();
		MapEdit.app.init(null, mapFrame, map);

		FileAccess fileAccess = new FileAccess();
	    fileAccess.init(null, _mieFileIn);

	    boolean noSetupFile = !_existsSetupFle;
	    RefObject<Boolean> isCanceled = new RefObject<Boolean>(false);
	    boolean isSuccess = fileAccess.read(isCanceled, noSetupFile);
	    
	    assertTrue(isSuccess);
	    assertFalse(isCanceled.value);
	}

	/*
	@Test
	public void testInvalidFormatRead() {
		String mieFileIn = "UnitTestData/invalid/data1mapEditor.mie";
		
		MapFrame mapFrame = new MapFrame();
		Map map = new Map();
		MapEdit.app.init(null, mapFrame, map);

		FileAccess fileAccess = new FileAccess();
	    fileAccess.init(null, mieFileIn);
	    
	    RefObject<Boolean> isCanceled = new RefObject<Boolean>(false);
	    boolean isSuccess = fileAccess.read(isCanceled, false);
	    
	    assertFalse(isSuccess);
	    assertFalse(isCanceled.value);
	}
	*/
	
	@Test
	public void tesReadWrite() {
		MapFrame mapFrame = new MapFrame();
		Map map = new Map();
		MapEdit.app.init(null, mapFrame, map);

		boolean isSuccess;
		
		// Read
		FileAccess fileAccessForRead = new FileAccess();
	    fileAccessForRead.init(null, _mieFileIn);
	    boolean noSetupFile = !_existsSetupFle;
	    RefObject<Boolean> isCanceled = new RefObject<Boolean>(false);
	    isSuccess = fileAccessForRead.read(isCanceled, noSetupFile);
	    assertTrue(isSuccess);
	    assertFalse(isCanceled.value);
	    
	    // Make directory for writing
	    File f = new File(_mieFileOut);
	    File outDir = f.getParentFile().getAbsoluteFile();
	    if(!outDir.exists()){
	    	outDir.mkdirs();
	    }
	    
	    // Write
		FileAccess fileAccessForWrite = new FileAccess();
	    fileAccessForWrite.init(null, _mieFileOut);
	    isSuccess = fileAccessForWrite.write();
	    assertTrue(isSuccess);
	    
	    // Check whether input and output is same.
	    File validOutDir = new File(_mieFileValidOut);
	    String validOutDirString = validOutDir.getParentFile().getAbsolutePath();
	    String mapPositionFileValidOut = validOutDirString + "/mapPosition.txt";
	    String networkFileValidOut = validOutDirString + "/network.txt";
	    
	    String outDirString = outDir.getAbsolutePath();
	    String mapPositionFileOut = outDirString + "/mapPosition.txt";
	    String networkFileOut = outDirString + "/network.txt";
	    
	    assertTrue(IsSameFileContents(_mieFileValidOut, _mieFileOut));
	    assertTrue(IsSameFileContents(mapPositionFileValidOut, mapPositionFileOut));
	    assertTrue(IsSameFileContents(networkFileValidOut, networkFileOut));
	}
	
	@Test
	public void testWrite() {
		String mieFileOut = TEST_OUT_DIR + "/FileAccessTest/tesWrite/mapEditor.mie";
	    File f = new File(mieFileOut);
    	
	    // Execute the test only 1 time.
	    if(f.exists()){
	    	return;
	    }
	    
	    // Make directory for writing
	    File outDir = f.getParentFile().getAbsoluteFile();
	    if(!outDir.exists()){
	    	outDir.mkdirs();
	    }
		
		MainWindow mainWindow = new MainWindow(null);
		MapFrame mapFrame = new MapFrame();
		Map map = new Map();
		MapEdit.app.init(mainWindow, mapFrame, map);
		mainWindow.setCentralWidget(mapFrame);
		mainWindow.init();
		map.init();
		
		// Make Intesec 0->1->2
		Intsec pIntsec;
		pIntsec = map.createIntsec(0);
		pIntsec.setMapPos(0, 0, 0);

		pIntsec = map.createIntsec(1);
		pIntsec.setMapPos(150, 150, 0);
		
		pIntsec = MapEdit.app.getMap().createIntsec(2);
		pIntsec.setMapPos(150, 350, 0);
		
		// Connect Intesec 0->1->2
		RefObject<Boolean> bAlready = new RefObject<Boolean>(false);
		map.createRoad(
				map.getIntsec(0),
				map.getIntsec(1),
                bAlready);

		map.createRoad(
				map.getIntsec(1),
				map.getIntsec(2),
                bAlready);
		
		// set intsecShape
		pIntsec = map.getIntsec(1);
		IntsecShape intsecShape = pIntsec.makeIntsecShape();
		pIntsec.setIntsecShape(intsecShape);
	    
	    // Write
		FileAccess fileAccessForWrite = new FileAccess();
	    fileAccessForWrite.init(null, mieFileOut);
	    boolean isSuccess = fileAccessForWrite.write();
	    assertTrue(isSuccess);
		
	    // output data paths
	    String mapPositionFileOut = TEST_OUT_DIR + "/FileAccessTest/tesWrite/mapPosition.txt";
	    String networkFileOut = TEST_OUT_DIR + "/FileAccessTest/tesWrite/network.txt";
	    String intersectionFileOut = TEST_OUT_DIR + "/FileAccessTest/tesWrite/intersection/000001.txt";
	    
	    String os = "linux";
	    String osName = System.getProperty("os.name");
	    if(osName!=null && osName.startsWith("Windows")) {
	    	os = "windows";
	    }
	    
	    // Valid data paths
	    String mieFileValidOut = "UnitTestData/" + VALID_OUT_DIR + "/" + os + "/FileAccessTest/tesWrite/mapEditor.mie";
	    String mapPositionFileValidOut = "UnitTestData/" + VALID_OUT_DIR + "/" + os + "/FileAccessTest/tesWrite/mapPosition.txt";
	    String networkFileValidOut = "UnitTestData/" + VALID_OUT_DIR + "/" + os + "/FileAccessTest/tesWrite/network.txt";
	    String intersectionFileValidOut = "UnitTestData/" + VALID_OUT_DIR + "/" + os + "/FileAccessTest/tesWrite/intersection/000001.txt";
	    
		// Load background image
	    assertTrue(IsSameFileContents(mieFileValidOut, mieFileOut));
	    assertTrue(IsSameFileContents(mapPositionFileValidOut, mapPositionFileOut));
	    assertTrue(IsSameFileContents(networkFileValidOut, networkFileOut));
	    assertTrue(IsSameFileContents(intersectionFileValidOut, intersectionFileOut));
	}
}
