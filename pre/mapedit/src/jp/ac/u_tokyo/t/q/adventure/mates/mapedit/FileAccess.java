package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;
import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.math.BigDecimal;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.StringTokenizer;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import javax.swing.JFrame;
import javax.swing.JOptionPane;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.resource.ResourceManager;

public class FileAccess {
	private static final String TITLE = "File access"; // Title
	private static final String SETUP_KEY_FILETYPE = "MATES_INPUTEDITOR_SETUP"; // Setup file key
	private static final String SETUP_KEY_VIEWMAP = "VIEWMAP";
	private static final String SETUP_KEY_VIEWMAGNI = "VIEWMAGNI";
	private static final String SETUP_KEY_CLEARVIEW = "CLEARVIEW";
	private static final String SETUP_KEY_SHOWID = "SHOWID";
	private static final String SETUP_KEY_BACKIMAGE = "BACKIMAGE";
	private static final String SETUP_KEY_BACKFILE = "BACKFILE";
	private static final String SETUP_KEY_BACKMAP = "BACKMAP";
	private static final String SETUP_KEY_BACKMAGNI = "BACKMAGNI";
	private static final String SETUP_VAL_FILETYPE = "1.0"; // Setup file value
	private static final int NETWORK_HEADER = 2; // Network file header
	private static final int NOLANE = -1; // There is no lane number
	private static final String SEP = System.lineSeparator(); // platform-dependent new line character
	private static final String VERTEX_HEADER = "vertex"; // vertex header in intersection file
	
	private JFrame _pParent; // Parent UI
	private String _setupFile; // Setup file
	private String _mapPosFile; // Map position file
	private String _networkFile; // Network file
	private String _errorFile; // Error file
	private String _intsecDirectory; // Intersection directory
	private ResourceManager _resourceManager = ResourceManager.getInstance();

	public FileAccess() {}
	
	/**
	 * Initializes this object.
	 * @param pParent
	 * @param pSetupFile
	 */
	public void init(JFrame pParent, final String pSetupFile) {
		File file = new File(pSetupFile);
		String path;

		_pParent = pParent;
		_setupFile = pSetupFile;
		path = file.getParentFile().getAbsolutePath() + File.separator;
		_mapPosFile = path + App.APP_MAPPOSFILE;
		_networkFile = path + App.APP_NETWORKFILE;
		_errorFile = path + App.APP_ERRORFILE;
		_intsecDirectory = path + App.APP_INTSEC_DIRECTORY;
		//System.out.println("File.init setup " + _setupFile);
		//System.out.println("File.init map position " + _mapPosFile);
		//System.out.println("File.init network " + _networkFile);
	}
	
	/**
	 * Reads files (If canceled, the data will not be changed).
	 * @param pCacncel
	 * @param noSetupFile
	 * @return
	 */
	public boolean read(RefObject<Boolean> pCacncel, boolean noSetupFile)
    {
        StringBuilder       message = new StringBuilder();
        BufferedReader      reader;
        String              line;
        double              doubleValue1, doubleValue2, magniX, magniY;
        String              stringValue1, stringValue2;
        boolean             boolValue;
        RefObject<Boolean>  ok1 = new RefObject<Boolean>(false);
        RefObject<Boolean>  ok2 = new RefObject<Boolean>(false);
        int                 maxX, maxY, minX, minY;
        Map                 pMap = MapEdit.app.getMap();
        MapFrame            pMapFrame = MapEdit.app.getMapFrame();
        RefObject<Iterator<Integer>> imi = new RefObject<Iterator<Integer>>(null);
        Intsec              pIntsec;

        // Checks file. cancel.
        pCacncel.value = true;
        if (!noSetupFile)
        {
            if (!checkFile(_setupFile)) {
            	String description = _resourceManager.getString("fileAccess.read.setupFileDoesNotExit");
                message.append(description).append(SEP).append(_setupFile);
                return errorMessage(message.toString());
            }
        }
        if (!checkFile(_mapPosFile)) {
        	String description = _resourceManager.getString("fileAccess.read.mapPositionFileDoesNotExit");
        	message.append(description).append(SEP).append(_mapPosFile);
            return errorMessage(message.toString());
        }
        if (!checkFile(_networkFile)) {
        	String description = _resourceManager.getString("fileAccess.read.networkFileDoesNotExit");
        	message.append(description).append(SEP).append(_networkFile);
            return errorMessage(message.toString());
        }

        // Clears data. Following operations can not be canceled.
        MapEdit.app.getMap().deleteAll();
        MapEdit.app.setDefault();
        pCacncel.value = false;

        // Reads setup file. Any path is permitted. If the invalid format, correct them.
        if (!noSetupFile)
        {
    		try {
    			reader = new BufferedReader(new FileReader(new File(_setupFile)));
    			StringTokenizer tokens = new StringTokenizer(reader.readLine());

	        	String key;
	        	key = tokens.nextToken();
	        	stringValue1 = tokens.nextToken();
	            if (!key.equals(SETUP_KEY_FILETYPE) || !stringValue1.equals(SETUP_VAL_FILETYPE)) {
	            	reader.close();
	            	String description = _resourceManager.getString("fileAccess.read.invalidFormat");
	                message.append(description).append(SEP).append(_setupFile);
	                return errorMessage(message.toString());
	            }
	            
	            while((line = reader.readLine()) != null)
	            {
	                tokens = new StringTokenizer(line);
	                
	                key = tokens.nextToken();
	                if (key.equals(SETUP_KEY_VIEWMAP))
	                {
	                    stringValue1 = tokens.nextToken();
	                    stringValue2 = tokens.nextToken();
	                    doubleValue1 = getPos(stringValue1, ok1);
	                    doubleValue2 = getPos(stringValue2, ok2);
	                    MapEdit.app.setViewMap(doubleValue1, doubleValue2);
	                }
	                else if (key.equals(SETUP_KEY_VIEWMAGNI))
	                {
	            		doubleValue1 = Double.parseDouble(tokens.nextToken());
	                    if (doubleValue1 < App.APP_MAGNI_MIN)
	                        doubleValue1 = App.APP_MAGNI_MIN;
	                    else if (doubleValue1 > App.APP_MAGNI_MAX)
	                        doubleValue1 = App.APP_MAGNI_MAX;
	                    MapEdit.app.setViewMagni(doubleValue1);
	                }
	                else if (key.equals(SETUP_KEY_CLEARVIEW))
	                {
	                	boolValue = ToBoolean(tokens.nextToken());
	                    MapEdit.app.setClearVivew(boolValue);
	                }
	                else if (key.equals(SETUP_KEY_SHOWID))
	                {
	                	boolValue = ToBoolean(tokens.nextToken());
	                    MapEdit.app.setShowId(boolValue);
	                }
	                else if (key.equals(SETUP_KEY_BACKIMAGE))
	                {
	                	boolValue = ToBoolean(tokens.nextToken());
	                    MapEdit.app.setBackImage(boolValue);
	                }
	                else if (key.equals(SETUP_KEY_BACKFILE))
	                {
	                	RefObject<String> refStringValue1 = new RefObject<String>("");
	                    if (!getQuoteString(line.toString(), key.length(), refStringValue1))
	                        stringValue1 = "";
	                    else
	                    	stringValue1 = refStringValue1.value;
	                    MapEdit.app.setBackFile(stringValue1);
	                }
	                else if (key.equals(SETUP_KEY_BACKMAP))
	                {
	                    stringValue1 = tokens.nextToken();
	                    stringValue2 = tokens.nextToken();
	                    doubleValue1 = getPos(stringValue1, ok1);
	                    doubleValue2 = getPos(stringValue2, ok2);
	                    MapEdit.app.setBackMap(doubleValue1, doubleValue2);
	                }
	                else if (key.equals(SETUP_KEY_BACKMAGNI))
	                {
	            		doubleValue1 = Double.parseDouble(tokens.nextToken());
	                    if      (doubleValue1 < App.APP_MAGNI_MIN)
	                        doubleValue1 = App.APP_MAGNI_MIN;
	                    else if (doubleValue1 > App.APP_MAGNI_MAX)
	                        doubleValue1 = App.APP_MAGNI_MAX;
	                    MapEdit.app.setBackMagni(doubleValue1);
	                }
	            }
	            reader.close();
    		} catch (IOException e) {
    			String description = _resourceManager.getString("fileAccess.read.cannotBeOpened");
                message.append(description).append(SEP).append(_setupFile);
                return errorMessage(message.toString());
    		}
        }

        // Reads map position file
        if (!readMapPos())
            return false;

        // Reads network file
        if (!readNetwork())
            return false;

        // Reads intersection files
        if(!readIntersection())
        	return false;
        
        // If there is no setup file, display position will be corrected.
        if (noSetupFile)
        {
            maxX = maxY = minX = minY = 0;
            pIntsec = pMap.nextIntsec(imi, true);
            while (pIntsec != null)
            {
                if (pIntsec.getMapPosX() > maxX)
                    maxX = (int) pIntsec.getMapPosX();
                if (pIntsec.getMapPosY() > maxY)
                    maxY = (int)pIntsec.getMapPosY();
                if (pIntsec.getMapPosX() < minX)
                    minX = (int)pIntsec.getMapPosX();
                if (pIntsec.getMapPosY() < minY)
                    minY = (int)pIntsec.getMapPosY();
                pIntsec = pMap.nextIntsec(imi);
            }
            magniX = (double)pMapFrame.getWidth()  / (maxX - minX);
            magniY = (double)pMapFrame.getHeight() / (maxY - minY);
            
            // For avoiding zero division
            if(Math.ulp(1.0) < magniX && Math.ulp(1.0) < magniY){
	            if (magniX < magniY)
	            {
	                MapEdit.app.setViewMagni(magniX);
	                MapEdit.app.setViewMap(minX, minY - (pMapFrame.getHeight() / magniX - (maxY - minY)) / 2);
	            }
	            else
	            {
	                MapEdit.app.setViewMagni(magniY);
	                MapEdit.app.setViewMap(minX - (pMapFrame.getWidth() / magniY - (maxX - minX)) / 2, minY);
	            }
            }
       }
       // MapEdit.app.getMap().debugTrace();
       return true;
    }
	
	/**
	 * Writes files.
	 * @return
	 */
	public boolean write() {
		boolean error, overwrite;
		StringBuilder message = new StringBuilder();
		BufferedWriter writer;
		RefObject<String> backFile = new RefObject<String>("");

		// Checks error
		error = checkError();
		if (error) {
			String description = _resourceManager.getString("fileAccess.write.problemExistsInData");
			message.append(description).append(SEP).append(_errorFile);
			if(JOptionPane.showConfirmDialog(_pParent, message.toString(), TITLE, JOptionPane.YES_NO_OPTION) != JOptionPane.YES_OPTION){
				return false;
			}
		}
		message.setLength(0);

		// Checks file
		overwrite = false;
		String confirmMessage = _resourceManager.getString("fileAccess.write.areYouSureToOverwrite");
		message.append(confirmMessage);
		if (checkFile(_setupFile)) {
			overwrite = true;
			message.append(SEP).append(_setupFile);
		}
		if (checkFile(_mapPosFile)) {
			overwrite = true;
			message.append(SEP).append(_mapPosFile);
		}
		if (checkFile(_networkFile)) {
			overwrite = true;
			message.append(SEP).append(_networkFile);
		}
		String[] paths = getIntsecFilePaths();
		for(String path : paths) {
			if (checkFile(path)) {
				overwrite = true;
				message.append(SEP).append(path);
			}
		}
		if (error) {
			if (checkFile(_errorFile)) {
				overwrite = true;
				message.append(SEP).append(_errorFile);
			}
		}
		if (overwrite) {
			if(JOptionPane.showConfirmDialog (_pParent, message.toString(), TITLE, JOptionPane.YES_NO_OPTION) != JOptionPane.YES_OPTION){
				return false;
			}
		}
		message.setLength(0);

		// Writes setup file
		try {
			writer = new BufferedWriter(new FileWriter(new File(_setupFile)));
			writer.append(SETUP_KEY_FILETYPE).append(' ')
					.append(SETUP_VAL_FILETYPE).append(SEP);
			writer.append(SETUP_KEY_VIEWMAP).append(' ')
					.append(ToFormattedString(MapEdit.app.getViewMapX()))
					.append(' ')
					.append(ToFormattedString(MapEdit.app.getViewMapY()))
					.append(SEP);
			writer.append(SETUP_KEY_VIEWMAGNI).append(' ')
					.append(ToFormattedString(MapEdit.app.getViewMagni()))
					.append(SEP);
			writer.append(SETUP_KEY_CLEARVIEW).append(' ')
					.append(ToFormattedString(MapEdit.app.getClearView()))
					.append(SEP);
			writer.append(SETUP_KEY_SHOWID).append(' ')
					.append(ToFormattedString(MapEdit.app.getShowId()))
					.append(SEP);
			writer.append(SETUP_KEY_BACKIMAGE).append(' ')
					.append(ToFormattedString(MapEdit.app.getBackImage()))
					.append(SEP);
			MapEdit.app.getBackFile(backFile);
			writer.append(SETUP_KEY_BACKFILE).append(" \"")
					.append(backFile.value).append("\"").append(SEP);
			writer.append(SETUP_KEY_BACKMAP).append(' ')
					.append(ToFormattedString(MapEdit.app.getBackMapX()))
					.append(' ')
					.append(ToFormattedString(MapEdit.app.getBackMapY()))
					.append(SEP);
			writer.append(SETUP_KEY_BACKMAGNI).append(' ')
					.append(ToFormattedString(MapEdit.app.getBackMagni()))
					.append(SEP);
			writer.close();
		} catch (IOException e) {
			String description = _resourceManager.getString("fileAccess.write.cannotBeOpened");
			message.append(description).append(SEP).append(_setupFile);
			return errorMessage(message.toString());
		}

		// Writes map position file
		if (!writeMapPos())
			return false;

		// Writes network file
		if (!writeNetwork())
			return false;

		if(!writeIntersection())
			return false;
		
		// Writes error file
		if (error) {
			if (!writeError())
				return false;
		}

		return true;
	}
	
	/**
	 * Checks weather it is a file or not
	 * @param pFile
	 * @return
	 */
	private boolean checkFile(String pFile) {
		File file = new File(pFile);
		return file.isFile();
	}
	
	/**
	 * Reads a map position file
	 * @return
	 */
	private boolean readMapPos() {
		StringBuilder message = new StringBuilder();
		BufferedReader ifs;
		String lineString;
		RefObject<String> refLineString = new RefObject<String>("");
		int lineNum, id, x, y, z;
		String[] tokens;
		Intsec pIntsec;
		RefObject<Boolean> okX = new RefObject<Boolean> (false);
		RefObject<Boolean> okY = new RefObject<Boolean> (false);
		RefObject<Boolean> okZ = new RefObject<Boolean> (false);
		
		// Reads a file
		try {
			ifs = new BufferedReader(new FileReader(new File(_mapPosFile)));

			// Sets intersection coordinate. It can be double-type but we will rounds the value.
			lineNum = 0;
			while ((lineString = ifs.readLine()) != null)
			{
				lineNum++;
				refLineString.value = lineString;
				AmuStringOperator.getAdjustString(refLineString);
				lineString = refLineString.value;
				if (!lineString.isEmpty()) {
					tokens = lineString.split(",");
					if (tokens.length != 3 && tokens.length != 4) {
						ifs.close();
						String description = _resourceManager.getString("fileAccess.readMapPos.invalidFormat");
						message.append(description).append(SEP)
								.append(_mapPosFile).append(SEP).append("Line:")
								.append(lineNum);
						return errorMessage(message.toString());
					}
					id = getIntsecId(tokens[0]);
					if (id == Map.MAP_NOID) {
						ifs.close();
						String description = _resourceManager.getString("fileAccess.readMapPos.invalidIntersectionId");
						message.append(description).append(SEP)
								.append(_mapPosFile).append(SEP).append("Line:")
								.append(lineNum).append(" ID:")
								.append(tokens[0]);
						return errorMessage(message.toString());
					}
					x = (int) getPos(tokens[1], okX);
					y = (int) getPos(tokens[2], okY);
					if (tokens.length == 4) // z coordinate is a option.
						z = (int) getPos(tokens[3], okZ);
					else
						z = (int) getPos("0", okZ);
					if (!okX.value || !okY.value || !okZ.value) {
						ifs.close();
						String description = _resourceManager.getString("fileAccess.readMapPos.invalidCoordinate");
						message.append(description).append(SEP)
								.append(_mapPosFile).append(SEP).append("Line:")
								.append(lineNum);
						return errorMessage(message.toString());
					}

					// Sets value. The ID must be unique.
					if (MapEdit.app.getMap().getIntsec(id) != null) {
						ifs.close();
						String description = _resourceManager.getString("fileAccess.readMapPos.duplicatedIntersections");
						message.append(description).append(SEP)
								.append(_mapPosFile).append(SEP).append("Line:")
								.append(lineNum).append(" ID:").append(id);
						return errorMessage(message.toString());
					}
					pIntsec = MapEdit.app.getMap().createIntsec(id);
					// Q_ASSERT(pIntsec != null);
					pIntsec.setMapPos(x, y, z);
				}
			}

			ifs.close();
		} catch (IOException e) {
			String description = _resourceManager.getString("fileAccess.readMapPos.cannotBeOpened");
			message.append(description).append(SEP).append(_mapPosFile);
			return errorMessage(message.toString());
		}

		return true;
	}
	
	/**
	 * Reads a network file
	 * @return
	 */
	private boolean readNetwork() {
		Map pMap = MapEdit.app.getMap();
		StringBuilder message = new StringBuilder();
		BufferedReader ifs;
		String lineString, lanes;
		RefObject<String> refLineString = new RefObject<String>("");
		int lineNum, token, id, idCon, laneOut, laneIn, intsecType, intsecTypeCon;
		String[] tokens;
		Intsec pIntsec;
		Intsec pIntsecCon;
		Road pRoad;
		RefObject<Boolean> already = new RefObject<Boolean>(false);
		RefObject<Iterator<Integer>> rmi = new RefObject<Iterator<Integer>>(null);
		
		try {
			// Reads a file
			ifs = new BufferedReader(new FileReader(new File(_networkFile)));

			// Sets intersection's connection information. Sets NOLANE to a opposite direction lane and checks error.
			lineNum = 0;
			while ((lineString = ifs.readLine()) != null)
			{
				lineNum++;
				refLineString.value = lineString;
				AmuStringOperator.getAdjustString(refLineString);
				lineString = refLineString.value;
				if (!lineString.isEmpty()) {
					tokens = lineString.split(",");
					if (tokens.length < 3) {
						ifs.close();
						String description = _resourceManager.getString("fileAccess.readNetwork.insufficientData");
						message.append(description).append(SEP)
								.append(_networkFile).append(SEP).append("Line:")
								.append(lineNum);
						return errorMessage(message.toString());
					}
					id = getIntsecId(tokens[0]);
					if (id == Map.MAP_NOID) {
						ifs.close();
						String description = _resourceManager.getString("fileAccess.readNetwork.invalidIntersectionId");
						message.append(description).append(SEP)
								.append(_networkFile).append(SEP).append("Line:")
								.append(lineNum).append(" ID:")
								.append(tokens[0]);
						return errorMessage(message.toString());
					}
					pIntsec = pMap.getIntsec(id);
					if (pIntsec == null) {
						ifs.close();
						String description = _resourceManager.getString("fileAccess.readNetwork.intersectionIdDoesNotExistInMapPos");
						message.append(description).append(SEP)
								.append(_networkFile).append(SEP)
								.append(_mapPosFile).append(SEP).append("Line:")
								.append(lineNum).append(" ID:").append(id);
						return errorMessage(message.toString());
					}
					lanes = tokens[1];
					if ((tokens.length - NETWORK_HEADER) * 2 != lanes.length()) {
						ifs.close();
						String description = _resourceManager.getString("fileAccess.readNetwork.contradictedLanesAndIntersections");
						message.append(description).append(SEP)
								.append(_networkFile).append(SEP).append("Line:")
								.append(lineNum);
						return errorMessage(message.toString());
					}

					// Sets connected intersection ID
					for (token = NETWORK_HEADER; token < tokens.length; token++) {
						idCon = getIntsecId(tokens[token]);
						if (idCon == Map.MAP_NOID) {
							ifs.close();
							String description = _resourceManager.getString("fileAccess.readNetwork.invalidConnectedIntersectionId");
							message.append(description).append(SEP)
									.append(_networkFile).append(SEP).append("Line:")
									.append(lineNum).append(" ID:")
									.append(tokens[token]);
							return errorMessage(message.toString());
						}
						if (idCon == id) {
							ifs.close();
							String description = _resourceManager.getString("fileAccess.readNetwork.sourceAndDestinationAreSame");
							message.append(description).append(SEP)
									.append(_networkFile).append(SEP).append("Line:")
									.append(lineNum).append(" ID:").append(idCon);
							return errorMessage(message.toString());
						}
						pIntsecCon = pMap.getIntsec(idCon);
						if (pIntsecCon == null) {
							ifs.close();
							String description = _resourceManager.getString("fileAccess.readNetwork.intersectionDoesNotExistInNewtork");
							message.append(description).append(SEP)
									.append(_networkFile).append(SEP).append("Line:")
									.append(lineNum).append(" ID:").append(idCon);
							return errorMessage(message.toString());
						}
						pRoad = pMap.createRoad(pIntsec, pIntsecCon, already);
						if (!already.value) {
							pRoad.setLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_OUT,
									NOLANE);
							pRoad.setLane(Road.ROAD_IT_SMALL, Road.ROAD_LT_IN,
									NOLANE);
							pRoad.setLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_OUT,
									NOLANE);
							pRoad.setLane(Road.ROAD_IT_LARGE, Road.ROAD_LT_IN,
									NOLANE);
						}
						laneOut = getLane(lanes
								.charAt((token - NETWORK_HEADER) * 2));
						laneIn = getLane(lanes
								.charAt((token - NETWORK_HEADER) * 2 + 1));
						if (token == NETWORK_HEADER)
							pIntsec.setFirstIntsecIdCon(idCon); // Overwrites the settings that was set by opposite side (2010.08.10 Asakawa)
						if (laneOut == NOLANE || laneIn == NOLANE) {
							ifs.close();
							String description = _resourceManager.getString("fileAccess.readNetwork.invalidNumberOfLanes");
							message.append(description).append(SEP)
									.append(_networkFile).append(SEP).append("Line:")
									.append(lineNum).append(" Lanes:")
									.append(lanes);
							return errorMessage(message.toString());
						}
						intsecType = pRoad.getIntsecType(id);
						// Q_ASSERT(intsecType != Road.ROAD_IT_NONE);
						if (pRoad.getLane(intsecType, Road.ROAD_LT_OUT) != NOLANE
								|| pRoad.getLane(intsecType, Road.ROAD_LT_IN) != NOLANE) {
							ifs.close();
							// Not accepts because it is indistinguishable (though it is distinguishable in MATES solver)
							String description = _resourceManager.getString("fileAccess.readNetwork.invalidNumberOfLanes");
							String idLabel = _resourceManager.getString("fileAccess.readNetwork.connectionId");
							message.append(description).append(SEP)
									.append(_networkFile).append(SEP).append("Line:")
									.append(lineNum).append(" ID:").append(id)
									.append(" ").append(idLabel).append(idCon);
							return errorMessage(message.toString());
						}
						pRoad.setLane(intsecType, Road.ROAD_LT_OUT, laneOut);
						pRoad.setLane(intsecType, Road.ROAD_LT_IN, laneIn);
					}
				}
			}
			ifs.close();
		}catch(IOException e){
			String description = _resourceManager.getString("fileAccess.readNetwork.cannotBeOpened");
			message.append(description).append(SEP).append(_networkFile);
			return errorMessage(message.toString());
		}

		// Checks a lane that connected a intersection
		pRoad = pMap.nextRoad(rmi, true);
		while (pRoad != null) {
			for (intsecType = 0; intsecType < Road.ROAD_IT_NUM; intsecType++) {
				if (pRoad.getLane(intsecType, Road.ROAD_LT_OUT) == NOLANE) {
					if (intsecType == Road.ROAD_IT_SMALL)
						intsecTypeCon = Road.ROAD_IT_LARGE;
					else
						intsecTypeCon = Road.ROAD_IT_SMALL;
					
					String description = _resourceManager.getString("fileAccess.readNetwork.someLanesDoesNotExist");
					String idLabel = _resourceManager.getString("fileAccess.readNetwork.connectionId");
					message.append(description).append(SEP)
							.append(_networkFile).append(SEP)
							.append("ID:")
							.append(pRoad.getIntsec(intsecType).getIntsecId())
							.append(" ").append(idLabel)
							.append(pRoad.getIntsec(intsecTypeCon)
									.getIntsecId());
					return errorMessage(message.toString());
				}
			}
			pRoad = pMap.nextRoad(rmi);
		}

		return true;
	}
	
	private boolean readIntersection() {
		// Make "intersection" directory
		File intsecDir = new File(_intsecDirectory);
		if (!intsecDir.exists()){
			//because intersection data is optional
			return true;
		}
		
		// 3 real numbers separated with "," like "-5.0, -5.0, 0.0"
		String regex = "^\\s*([+-]?\\d+\\.?\\d*|\\d*\\.\\d+)\\s*,\\s*([+-]?\\d+\\.?\\d*|\\d*\\.\\d+)\\s*,\\s*([+-]?\\d+\\.?\\d*|\\d*\\.\\d+)\\s*$";
		Pattern pattern = Pattern.compile(regex);
		
		for (File file : intsecDir.listFiles()) {
			if (file.isDirectory()){
				continue;
			}
			
			String fileName = file.getName();
			if (!fileName.matches("[0-9]{6}\\.txt")) {
				continue;
			}
		
			// get defined intersection
			Map pMap = MapEdit.app.getMap();
			int intsecId = Integer.valueOf(fileName.substring(0, fileName.lastIndexOf('.')));
			Intsec pIntsec = pMap.getIntsec(intsecId);
			if(pIntsec==null) {
				continue;
			}
			int roadNum = pIntsec.getRoadNum();
			int cornerNum = roadNum * 2;
			boolean isIllegalFormat = false;
			ArrayList<double[]> coords = new ArrayList<double[]>();
			
			// read intersection data from the file
			String path = _intsecDirectory + File.separator + fileName;
			try {
				BufferedReader reader = new BufferedReader(new InputStreamReader(new FileInputStream(new File(path)), "UTF-8"));
				String line;
				while((line = reader.readLine()) != null) {
					line = line.trim();
					
					if(line.equals(VERTEX_HEADER)) {
						// read "vertex" section
						while(coords.size() < cornerNum) {
							line = reader.readLine();
							if(line==null) {
								isIllegalFormat = true;
								break;
							}
							
							if(line.trim().startsWith("#")) {
								// This line is comment
								continue;
							}
							
							Matcher m = pattern.matcher(line);
							if (!m.find()){
								isIllegalFormat = true;
								break;
							}
							double[] coord = {
								Double.parseDouble(m.group(1)),
								Double.parseDouble(m.group(2)),
								Double.parseDouble(m.group(3))
							};
							coords.add(coord);
						}
					}else if(line.matches("^[tlsrTLSR].*$")) {
						pIntsec.addDirectionLine(line);
					}else if(line.matches("^[0-9#].*$")) {
						// Note: All comment before vertex section will be saved as lane connectivity info.
						pIntsec.addLanesLine(line);
					}
				}
				reader.close();
			} catch (IOException e) {
				String description = _resourceManager.getString("fileAccess.readIntersection.cannotBeOpened");
				errorMessage(String.format("%s\n%s", description, path));
				continue;
			}
			
			if(isIllegalFormat) {
				String description = _resourceManager.getString("fileAccess.readIntersection.invalidShapeData");
				errorMessage(String.format("%s\n%s", description, path));
				continue;
			}
			
			// add shape to intersection
			IntsecShape intsecShape = pIntsec.makeIntsecShape();
			for(int i=0; i<coords.size(); i++) {
				double[] coord = coords.get(i);
				intsecShape.setCorner(i, coord[0], coord[1], coord[2]);
			}
			pIntsec.setIntsecShape(intsecShape);
		}
		
		return true;
	}
	
	/**
	 * Gets intersection id and checks it. If it has error, returns MAP_NOID.
	 * @param pIntsecId
	 * @return
	 */
	private int getIntsecId(final String pIntsecId) {
		int id = -1;
		boolean ok;

		try {
			id = Integer.parseInt(pIntsecId);
			ok = true;
		} catch (NumberFormatException e) {
			ok = false;
		}

		if (!ok)
			return Map.MAP_NOID;
		if (id < Map.MAP_INTSEC_ID_MIN || id > Map.MAP_INTSEC_ID_MAX)
			return Map.MAP_NOID;
		return id;
	}
	
	/**
	 * Gets position and checks it. If it has error, sets false to "Ok" and corrects the data.
	 * @param pPos
	 * @param pOk
	 * @return
	 */
	private double getPos(final String pPos, RefObject<Boolean> pOk) {
		double pos = -1.0;

		try {
			pos = Double.parseDouble(pPos);
			pOk.value = true;
		} catch (NumberFormatException e) {
			pOk.value = false;
		}

		if (!pOk.value)
			return 0;
		else {
			if (pos < App.APP_POS_MIN) {
				pOk.value = false;
				return App.APP_POS_MIN;
			} else if (pos > App.APP_POS_MAX) {
				pOk.value = false;
				return App.APP_POS_MAX;
			}
		}
		return pos;
	}
	
	/**
	 * Gets numbers of lanes. If it has error, returns NOLANE.
	 * @param lane
	 * @return
	 */
	private int getLane(final char lane) {
		if (lane < '0' || lane > '9')
			return NOLANE;
		else
			return lane - '0';
	}
	
	/**
	 * Writes map position file
	 * @return
	 */
	private boolean writeMapPos() {
		Map pMap = MapEdit.app.getMap();
		StringBuilder message = new StringBuilder();
		BufferedWriter writer;
		RefObject<Iterator<Integer>> imi = new RefObject<Iterator<Integer>>(null);
		Intsec pIntsec;

		try {
			writer = new BufferedWriter(new FileWriter(new File(_mapPosFile)));
			pIntsec = pMap.nextIntsec(imi, true);
			while (pIntsec != null) {
				writer.append(String.valueOf(pIntsec.getIntsecId()))
						.append(",")
						.append(ToFormattedString(pIntsec.getMapPosX()))
						.append(",")
						.append(ToFormattedString(pIntsec.getMapPosY()))
						.append(",")
						.append(ToFormattedString(pIntsec.getMapPosZ()))
						.append(SEP);
				pIntsec = pMap.nextIntsec(imi);
			}
			writer.close();
		} catch (IOException e) {
			String description = _resourceManager.getString("fileAccess.writeMapPos.cannotBeOpened");
			message.append(description).append(SEP).append(_mapPosFile);
			return errorMessage(message.toString());
		}

		return true;
	}
	
	/**
	 * Writes network file
	 * @return
	 */
	private boolean writeNetwork() {
		Map pMap = MapEdit.app.getMap();
		StringBuilder message = new StringBuilder();
		StringBuilder lanes = new StringBuilder();
		StringBuilder ids = new StringBuilder();
		BufferedWriter writer;
		RefObject<Iterator<Integer>> imi = new RefObject<Iterator<Integer>>(null);
		Intsec pIntsec;
		RefObject<Iterator<Double>> iami = new RefObject<Iterator<Double>>(null);
		Road pRoad;
		RefObject<Integer> intsecIdCon = new RefObject<Integer>(0);
		int intsecType;

		try {
			writer = new BufferedWriter(new FileWriter(new File(_networkFile)));
			pIntsec = pMap.nextIntsec(imi, true);
			while (pIntsec != null) {
				lanes.setLength(0);
				ids.setLength(0);
				pRoad = pIntsec.nextRoadByAngle(iami, true, intsecIdCon);
				if (pRoad != null) {
					while (pRoad != null) {
						intsecType = pRoad.getIntsecType(pIntsec.getIntsecId());
						// Q_ASSERT(intsecType.value != Road.ROAD_IT_NONE);
						lanes.append(
								pRoad.getLane(intsecType, Road.ROAD_LT_OUT))
								.append(pRoad.getLane(intsecType,
										Road.ROAD_LT_IN));
						ids.append(",").append(intsecIdCon.value);
						pRoad = pIntsec.nextRoadByAngle(iami, false,
								intsecIdCon);
					}
					// qDebug("FileAccess.writeNetwork id=%d lanes='%s' ids='%s'",
					// pIntsec.getIntsecId(), lanes.str().c_str(), ids.str().c_str());
					writer.append(String.valueOf(pIntsec.getIntsecId()))
							.append(",").append(lanes.toString())
							.append(ids.toString()).append(SEP);
				}
				pIntsec = pMap.nextIntsec(imi);
			}
			writer.close();
		} catch (IOException e) {
			String description = _resourceManager.getString("fileAccess.writeNetwork.cannotBeOpened");
			message.append(description).append(SEP).append(_networkFile);
			return errorMessage(message.toString());
		}
		return true;
	}
	/**
	 * return intersection file paths to be written
	 * @return path strings
	 */
	private String[] getIntsecFilePaths() {
		ArrayList<String> paths = new ArrayList<String>();
		
	    Map pMap = MapEdit.app.getMap();
	    RefObject<Iterator<Integer>> imi = new RefObject<Iterator<Integer>>(null);
	    Intsec pIntsec = pMap.nextIntsec(imi, true);
	    while (pIntsec != null) {
	    	int intsecId = pIntsec.getIntsecId();
	    	String path = String.format("%s/%d.txt", _intsecDirectory, intsecId);
	    	paths.add(path);
	    	pIntsec = pMap.nextIntsec(imi);
	    }
		
		return paths.toArray(new String[paths.size()]);
	}
	
	private boolean writeIntersection() {
		// count how many intsec has the shape.
		int numShapes = 0;
		Map pMap = MapEdit.app.getMap();
		RefObject<Iterator<Integer>> imi = new RefObject<Iterator<Integer>>(null);
		Intsec pIntsec = pMap.nextIntsec(imi, true);
		while (pIntsec != null) {
			IntsecShape intsecShape = pIntsec.getIntsecShape();
			if(intsecShape != null) {
				numShapes++;
			}
	    	pIntsec = pMap.nextIntsec(imi);
		}
		
		if(numShapes==0) {
			return true;
		}
		
		// Make "intersection" directory
		File intsecDir = new File(_intsecDirectory);
	    if ((!intsecDir.exists())  && (!intsecDir.mkdir())){
	    	return false;
	    }

	    // Write files
	    imi = new RefObject<Iterator<Integer>>(null);
	    pIntsec = pMap.nextIntsec(imi, true);
	    while (pIntsec != null) {
	    	int intsecId = pIntsec.getIntsecId();
	    	IntsecShape intsecShape = pIntsec.getIntsecShape();
	    	if(intsecShape==null) {
	    		pIntsec = pMap.nextIntsec(imi);
	    		continue;
	    	}
	    	int numVertices = intsecShape.getNumVertices();

	    	try {
	    		String path = String.format("%s/%06d.txt", _intsecDirectory, intsecId);
	    	    BufferedWriter writer = new BufferedWriter(new OutputStreamWriter(new FileOutputStream(new File(path)), "UTF-8"));
	    		
	    		writer.append(pIntsec.getDirectionLines());
	    		writer.append(pIntsec.getLanesLines());
	    		writer.append(VERTEX_HEADER).append(SEP);
	    		for(int i=0; i<numVertices; i++) {
	    			double[] coord = intsecShape.getCorner(i);
	    			writer.
	    				append(String.valueOf(coord[0])).append(",").
	    				append(String.valueOf(coord[1])).append(",").
	    				append(String.valueOf(coord[2])).append(SEP);
	    		}
	    		writer.close();
			} catch (IOException e) {
				StringBuilder message = new StringBuilder();
				String description = _resourceManager.getString("fileAccess.writeNetwork.cannotBeOpened");
				message.append(description).append(SEP).append(_networkFile);
				return errorMessage(message.toString());
			}

	    	pIntsec = pMap.nextIntsec(imi);
	    }
	    
		return true;
	}
	
	/**
	 * Checks error. If it has error, returns true
	 * @return
	 */
	private boolean checkError() {
		Map pMap = MapEdit.app.getMap();
		RefObject<Iterator<Integer>>  imi = new RefObject<Iterator<Integer>> (null);
		Intsec pIntsec;
		RefObject<Iterator<Integer>> rmi = new RefObject<Iterator<Integer>>(null);
		Road pRoad;

		pIntsec = pMap.nextIntsec(imi, true);
		while (pIntsec != null) {
			if (pIntsec.checkError())
				return true;
			pIntsec = pMap.nextIntsec(imi);
		}
		pRoad = pMap.nextRoad(rmi, true);
		while (pRoad != null) {
			if (pRoad.checkError())
				return true;
			pRoad = pMap.nextRoad(rmi);
		}

		return false;
	}
	
	/**
	 * Writes error file
	 * @return
	 */
	private boolean writeError() {
		Map pMap = MapEdit.app.getMap();
		BufferedWriter writer;
		StringBuilder message = new StringBuilder();
		RefObject<Iterator<Integer>> imi = new RefObject<Iterator<Integer>>(null);
		Intsec pIntsec;
		RefObject<Iterator<Integer>> rmi = new RefObject<Iterator<Integer>>(null);
		Road pRoad;
		RefObject<String> messagePart = new RefObject<String>("");
		int errorIntsec, errorRoad;

		errorIntsec = errorRoad = 0;

		try {
			writer = new BufferedWriter(new FileWriter(new File(_errorFile)));

			pIntsec = pMap.nextIntsec(imi, true);
			while (pIntsec != null) {
				if (pIntsec.checkError()) {
					pIntsec.getErrorMessage(messagePart);
					String label = _resourceManager.getString("fileAccess.writeError.intersectionId");
					writer.append(label).append(":")
							.append(String.valueOf(pIntsec.getIntsecId()))
							.append(SEP).append(messagePart.value)
							.append(SEP);
					errorIntsec++;
				}
				pIntsec = pMap.nextIntsec(imi);
			}
			pRoad = pMap.nextRoad(rmi, true);
			while (pRoad != null) {
				if (pRoad.checkError()) {
					pRoad.getErrorMessage(messagePart);
					String label = _resourceManager.getString("fileAccess.writeError.intersectionIdForRoad");
					writer.append(label).append(":")
							.append(String.valueOf(pRoad.getIntsec(
									Road.ROAD_IT_SMALL).getIntsecId()))
							.append('-')
							.append(String.valueOf(pRoad.getIntsec(
									Road.ROAD_IT_LARGE).getIntsecId()))
							.append(SEP)
							.append(String.valueOf(messagePart.value))
							.append(SEP);
					errorRoad++;
				}
				pRoad = pMap.nextRoad(rmi);
			}
			
			String totalLabel = _resourceManager.getString("fileAccess.writeError.total");
			String intsecLabel = _resourceManager.getString("fileAccess.writeError.numberOfIntersections");
			String roadLabel = _resourceManager.getString("fileAccess.writeError.numberOfRoads");
			writer.newLine();
			writer.append(totalLabel).append(" ").append(intsecLabel).append(" ").append(String.valueOf(errorIntsec))
					.append(" ").append(roadLabel).append(" ").append(String.valueOf(errorRoad));
			writer.newLine();

			writer.close();
		} catch (IOException e) {
			String description = _resourceManager.getString("fileAccess.writeError.cannotBeOpened");
			message.append(description).append(SEP).append(_errorFile);
			return errorMessage(message.toString());
		}

		return true;
	}
	
	/**
	 * Extracts character string from "...". It can not be Japanese. If error occurred, return false.
	 * @param pSource
	 * @param startPos
	 * @param pQuote
	 * @return
	 */
	private boolean getQuoteString(final String pSource, int startPos, RefObject<String> pQuote) {
		int pos, len;

		pQuote.value = "";
		len = pSource.length();
		if (startPos >= len - 1)
			return false;
		for (pos = startPos; pos < len; pos++) {
			if (pSource.charAt(pos) == '\"')
				break;
		}
		if (pos == len)
			return false;
		for (pos++; pos < len; pos++) {
			if (pSource.charAt(pos) == '\"')
				break;
			pQuote.value += pSource.charAt(pos);
		}
		if (pos == len)
			return false;
		// qDebug("FileAccess.getQuoteString '%s'.'%s'", &(pSource[startPos]), pQuote.c_str());
		return true;
	}
	
	/**
	 * Show error message. Always returns false.
	 * @param pMessage Error message
	 * @return false
	 */
	private boolean errorMessage(final String pMessage) {
		JOptionPane.showMessageDialog(_pParent, pMessage, TITLE, JOptionPane.ERROR_MESSAGE);
		return false;
	}
	
	private static String ToFormattedString(double value){
		String stringValue;
		if(value % 1 ==0){
			// If value is whole number, we want to omit decimal part.
			stringValue = String.valueOf((int)value);
		}else{
			// We never use scientific notation.
			stringValue = BigDecimal.valueOf(value).toPlainString();
		}
		return stringValue;
	}
	
	/**
	 * Convert boolean value to C/C++ style integer string.
	 * @param value
	 * @return If the value is true, return "1". other return "0".
	 */
	private static String ToFormattedString(boolean value){
		return String.valueOf((value) ? 1 : 0);
	}
	
	/**
	 * Convert C/C++ style integer string to boolean value
	 * @param word
	 * @return If the word is "1", return true. other return false.
	 */
	private static boolean ToBoolean(String word){
		try {
	        int i = Integer.parseInt(word);
	        return (i==1 ? true : false);
	    } catch (NumberFormatException e) {
	        return false;
	    }
	}
}
