package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

public class OSM2MapEditSetup {
	private String _osm2MatesSetup = "1.1";
	private boolean _osm = false;
	private boolean _noConfirm = false;
	private int _reportIntv = 1000;
	private String _inputOSMFile = "osm/map.osm";
	private String _outputDirectory = "output";
	private double _latMin = -10000;
	private double _latMax = 10000;
	private double _lonMin = -10000;
	private double _lonMax = 10000;
	private boolean _latLonJapan = false;
	private boolean _modify = false;
	private double _modMergeLen = 30;
	private int _modeMergeFind = 15;
	private int _modForceOneLane = -1;
	private int _osmLaneMotortway = 1;
	private int _osmLaneMortotwayLink = 1;
	private int _osmLaneTrunk = 1;
	private int _osmLaneTrunkLink = 1;
	private int _osmLanePrimary = 1;
	private int _osmLanePrimaryLink = 1;
	private int _osmLaneSecondary = 1;
	private int _osmLaneTertiary = 1;
	private int _osmLaneUnclassified = 1;
	private int _osmLaneResudential = 1;

	public OSM2MapEditSetup() {}

	public void setOSM2MatesSetup(String value){
		_osm2MatesSetup = value;
	}
	public void setOSM(boolean value){
		_osm = value;
	}
	public void setNoConfirm(boolean value){
		_noConfirm = value;
	}
	public void setReportIntv(int value){
		_reportIntv = value;
	}
	public void setInputOSMFile(String value){
		_inputOSMFile = value;
	}
	public void setOutputDirectory(String value){
		_outputDirectory = value;
	}
	public String getOutputDirectory(){
		return _outputDirectory;
	}
	public void setLatMin(double value){
		_latMin = value;
	}
	public void setLatMax(double value){
		_latMax = value;
	}
	public void setLonMin(double value){
		_lonMin = value;
	}
	public void setLonMax(double value){
		_lonMax = value;
	}
	public void setLatLonJapan(boolean value){
		_latLonJapan = value;
	}
	public void setModify(boolean value){
		_modify = value;
	}
	public void setModMergeLen(double value){
		_modMergeLen = value;
	}
	public void setModeMergeFind(int value){
		_modeMergeFind = value;
	}
	public void setModForceOneLane(int value){
		_modForceOneLane = value;
	}
	public void setOsmLaneMotortway(int value){
		_osmLaneMotortway = value;
	}
	public void setOsmLaneMortotwayLink(int value){
		_osmLaneMortotwayLink = value;
	}
	public void setOsmLaneTrunk(int value){
		_osmLaneTrunk = value;
	}
	public void setOsmLaneTrunkLink(int value){
		_osmLaneTrunkLink = value;
	}
	public void setOsmLanePrimary(int value){
		_osmLanePrimary = value;
	}
	public void setOsmLanePrimaryLink(int value){
		_osmLanePrimaryLink = value;
	}
	public void setOsmLaneSecondary(int value){
		_osmLaneSecondary = value;
	}
	public void setOsmLaneTertiary(int value){
		_osmLaneTertiary = value;
	}
	public void setOsmLaneUnclassified(int value){
		_osmLaneUnclassified = value;
	}
	public void setOsmLaneResudential(int value){
		_osmLaneResudential = value;
	}
//	/**
//	 * write setup file for advmates-osm2mates
//	 * @param path setup file path.
//	 * @return true in success, false in other.
//	 * @throws IOException
//	 */
//	public boolean write(String path) throws IOException {
//		File file = new File(path);
//		BufferedWriter writer = new BufferedWriter(new FileWriter(file));
//
//		writer.append("# ascii character only");
//		writer.append(newLine);
//		writer.append(newLine);
//
//		writer.append("# version");
//		writer.append(newLine);
//		writer.append(String.format("OSM2MATES_SETUP            \"%s\"", _osm2MatesSetup));
//		writer.append(newLine);
//		writer.append(newLine);
//
//		writer.append("# osm, default = false");
//		writer.append(newLine);
//		writer.append(String.format("OSM                        %b", _osm));
//		writer.append(newLine);
//		writer.append(newLine);
//
//		writer.append("# modify, default = false");
//		writer.append(newLine);
//		writer.append(String.format("MODIFY                     \"%b\"", _modify));
//		writer.append(newLine);
//		writer.append(newLine);
//
//		writer.append("# file, directory, default = \"\"");
//		writer.append(newLine);
//		writer.append(String.format("INPUT_OSM_FILE             \"%s\"", _inputOSMFile));
//		writer.append(newLine);
//		writer.append(String.format("OUTPUT_DIR                 \"%s\"", _outputDirectory));
//		writer.append(newLine);
//		writer.append(newLine);
//
//		writer.append("# no confirm , default = false");
//		writer.append(newLine);
//		writer.append(String.format("NO_CONFIRM                %b", _noConfirm));
//		writer.append(newLine);
//		writer.append(newLine);
//
//		writer.append("# report intervel (ms), default = 1000");
//		writer.append(newLine);
//		writer.append(String.format("REPORT_INTV               %d", _reportIntv));
//		writer.append(newLine);
//		writer.append(newLine);
//
//		writer.append("# latitude, longitude min/max, default = -10000, 10000");
//		writer.append(newLine);
//		writer.append(String.format("LAT_MIN                   %f", _latMin));
//		writer.append(newLine);
//		writer.append(String.format("LAT_MAX                   %f", _latMax));
//		writer.append(newLine);
//		writer.append(String.format("LON_MIN                   %f", _lonMin));
//		writer.append(newLine);
//		writer.append(String.format("LON_MAX                   %f", _lonMax));
//		writer.append(newLine);
//		writer.append(newLine);
//
//		writer.append("# japan geodetic for min/max, need latitude and longitude");
//		writer.append(newLine);
//		writer.append("#   default = false");
//		writer.append(newLine);
//		writer.append(String.format("LATLON_JAPAN              %b", _latLonJapan));
//		writer.append(newLine);
//		writer.append(newLine);
//
//		writer.append("# osm lane, 0 = no road, default = 1");
//		writer.append(newLine);
//		writer.append(String.format("OSM_LANE_MOTORWAY         %d", _osmLaneMotortway));
//		writer.append(newLine);
//		writer.append(String.format("OSM_LANE_MOTORWAY_LINK         %d", _osmLaneMortotwayLink));
//		writer.append(newLine);
//		writer.append(String.format("OSM_LANE_TRUNK         %d", _osmLaneTrunk));
//		writer.append(newLine);
//		writer.append(String.format("OSM_LANE_TRUNK_LINK         %d", _osmLaneTrunkLink));
//		writer.append(newLine);
//		writer.append(String.format("OSM_LANE_PRIMARY         %d", _osmLanePrimary));
//		writer.append(newLine);
//		writer.append(String.format("OSM_LANE_PRIMARY_LINK         %d", _osmLanePrimaryLink));
//		writer.append(newLine);
//		writer.append(String.format("OSM_LANE_SECONDARY         %d", _osmLaneSecondary));
//		writer.append(newLine);
//		writer.append(String.format("OSM_LANE_TERTIARY         %d", _osmLaneTertiary));
//		writer.append(newLine);
//		writer.append(String.format("OSM_LANE_UNCLASSIFIED         %d", _osmLaneUnclassified));
//		writer.append(newLine);
//		writer.append(String.format("OSM_LANE_RESIDENTIAL         %d", _osmLaneResudential));
//		writer.append(newLine);
//		writer.append(newLine);
//
//		if(_modify){
//			writer.append("# merge length, -1 = no merge, default = 30.0");
//			writer.append(newLine);
//			writer.append(String.format("MOD_MERGE_LEN             %f", _modMergeLen));
//			writer.append(newLine);
//			writer.append(newLine);
//
//			writer.append("# find count of next intersection for merge, default = 15");
//			writer.append(newLine);
//			writer.append(String.format("MOD_MERGE_FIND            %d", _modeMergeFind));
//			writer.append(newLine);
//			writer.append(newLine);
//
//			writer.append("# force one lane, <val> or less lane -> 1 lane, -1 = no change");
//			writer.append(newLine);
//			writer.append("#   default = -1");
//			writer.append(newLine);
//			writer.append(String.format("MOD_FORCE_ONE_LANE        %d", _modForceOneLane));
//			writer.append(newLine);
//		}
//
//		writer.close();
//
//		return true;
//	}

	public String toString() {
		StringBuilder writer = new StringBuilder();
		String newLine = System.lineSeparator();

		writer.append("# ascii character only");
		writer.append(newLine);
		writer.append(newLine);

		writer.append("# version");
		writer.append(newLine);
		writer.append(String.format("OSM2MATES_SETUP            \"%s\"", _osm2MatesSetup));
		writer.append(newLine);
		writer.append(newLine);

		writer.append("# osm, default = false");
		writer.append(newLine);
		writer.append(String.format("OSM                        %b", _osm));
		writer.append(newLine);
		writer.append(newLine);

		writer.append("# modify, default = false");
		writer.append(newLine);
		writer.append(String.format("MODIFY                     \"%b\"", _modify));
		writer.append(newLine);
		writer.append(newLine);

		writer.append("# file, directory, default = \"\"");
		writer.append(newLine);
		writer.append(String.format("INPUT_OSM_FILE             \"%s\"", _inputOSMFile));
		writer.append(newLine);
		writer.append(String.format("OUTPUT_DIR                 \"%s\"", _outputDirectory));
		writer.append(newLine);
		writer.append(newLine);

		writer.append("# no confirm , default = false");
		writer.append(newLine);
		writer.append(String.format("NO_CONFIRM                %b", _noConfirm));
		writer.append(newLine);
		writer.append(newLine);

		writer.append("# report intervel (ms), default = 1000");
		writer.append(newLine);
		writer.append(String.format("REPORT_INTV               %d", _reportIntv));
		writer.append(newLine);
		writer.append(newLine);

		writer.append("# latitude, longitude min/max, default = -10000, 10000");
		writer.append(newLine);
		writer.append(String.format("LAT_MIN                   %f", _latMin));
		writer.append(newLine);
		writer.append(String.format("LAT_MAX                   %f", _latMax));
		writer.append(newLine);
		writer.append(String.format("LON_MIN                   %f", _lonMin));
		writer.append(newLine);
		writer.append(String.format("LON_MAX                   %f", _lonMax));
		writer.append(newLine);
		writer.append(newLine);

		writer.append("# japan geodetic for min/max, need latitude and longitude");
		writer.append(newLine);
		writer.append("#   default = false");
		writer.append(newLine);
		writer.append(String.format("LATLON_JAPAN              %b", _latLonJapan));
		writer.append(newLine);
		writer.append(newLine);

		writer.append("# osm lane, 0 = no road, default = 1");
		writer.append(newLine);
		writer.append(String.format("OSM_LANE_MOTORWAY         %d", _osmLaneMotortway));
		writer.append(newLine);
		writer.append(String.format("OSM_LANE_MOTORWAY_LINK         %d", _osmLaneMortotwayLink));
		writer.append(newLine);
		writer.append(String.format("OSM_LANE_TRUNK         %d", _osmLaneTrunk));
		writer.append(newLine);
		writer.append(String.format("OSM_LANE_TRUNK_LINK         %d", _osmLaneTrunkLink));
		writer.append(newLine);
		writer.append(String.format("OSM_LANE_PRIMARY         %d", _osmLanePrimary));
		writer.append(newLine);
		writer.append(String.format("OSM_LANE_PRIMARY_LINK         %d", _osmLanePrimaryLink));
		writer.append(newLine);
		writer.append(String.format("OSM_LANE_SECONDARY         %d", _osmLaneSecondary));
		writer.append(newLine);
		writer.append(String.format("OSM_LANE_TERTIARY         %d", _osmLaneTertiary));
		writer.append(newLine);
		writer.append(String.format("OSM_LANE_UNCLASSIFIED         %d", _osmLaneUnclassified));
		writer.append(newLine);
		writer.append(String.format("OSM_LANE_RESIDENTIAL         %d", _osmLaneResudential));
		writer.append(newLine);
		writer.append(newLine);

		if(_modify){
			writer.append("# merge length, -1 = no merge, default = 30.0");
			writer.append(newLine);
			writer.append(String.format("MOD_MERGE_LEN             %f", _modMergeLen));
			writer.append(newLine);
			writer.append(newLine);

			writer.append("# find count of next intersection for merge, default = 15");
			writer.append(newLine);
			writer.append(String.format("MOD_MERGE_FIND            %d", _modeMergeFind));
			writer.append(newLine);
			writer.append(newLine);

			writer.append("# force one lane, <val> or less lane -> 1 lane, -1 = no change");
			writer.append(newLine);
			writer.append("#   default = -1");
			writer.append(newLine);
			writer.append(String.format("MOD_FORCE_ONE_LANE        %d", _modForceOneLane));
			writer.append(newLine);
		}

		return writer.toString();
	}
}
