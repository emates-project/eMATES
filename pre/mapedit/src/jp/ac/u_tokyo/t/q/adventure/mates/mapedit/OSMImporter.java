package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.Window;
import java.io.BufferedWriter;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStreamWriter;

import javax.swing.JOptionPane;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.resource.ResourceManager;


public class OSMImporter {
	private static OSMImporter instance = null;

	public static OSMImporter getInstance () {
		if (instance == null) {
			instance = new OSMImporter ();
		}
		return instance;
	}

	protected String osmImportCommand;

	protected OSMImporter () {
		osmImportCommand = null;

		//dialog = new OSM2MateProgressDialog ();
		String command = System.getProperty("mapedit.osm_importer");
		if (command != null) {
			File commandFile = new File (command);
			if (commandFile.exists() && commandFile.isFile() && commandFile.canExecute()) {
				osmImportCommand = command;
			}
		}

	}

	public boolean hasCoomandPath () {
		return osmImportCommand != null;
	}

	public boolean writeSettingFile (OSM2MapEditSetup setup, Window parent) throws IOException {
		ResourceManager rm = ResourceManager.getInstance();

		File outputDir = new File(setup.getOutputDirectory());
		if (outputDir.exists()) {
			if (!outputDir.isDirectory()) {
				String msg = rm.getString("OSMImporter.writeSettingFile.error.outputDirExistsAsFile.message");
				String title = rm.getString("OSMImporter.writeSettingFile.error.outputDirExistsAsFile.title");
				JOptionPane.showMessageDialog(parent, msg, title, JOptionPane.ERROR_MESSAGE);

				return false;
			}
		} else {
			if (!outputDir.mkdirs()) {
				String msg = rm.getString("OSMImporter.writeSettingFile.error.mkdirsFailed.message");
				String title = rm.getString("OSMImporter.writeSettingFile.error.mkdirsFailed.title");
				JOptionPane.showMessageDialog(parent, msg, title, JOptionPane.ERROR_MESSAGE);

				return false;
			}
		}

		File setupFile = new File (outputDir, "osm2mates_setup.txt");
		if (setupFile.exists()) {
			// overwrite?
			String msg = rm.getString("OSMImporter.writeSettingFile.confirm.overwrite.message");
			String title = rm.getString("OSMImporter.writeSettingFile.confirm.overwrite.title");
			int ret = JOptionPane.showConfirmDialog(parent, msg, title, JOptionPane.YES_NO_OPTION, JOptionPane.QUESTION_MESSAGE);
			if (ret != JOptionPane.OK_OPTION) {
				// user reject overwrite.
				return false;
			}
		}

		BufferedWriter writer = new BufferedWriter (new OutputStreamWriter (new FileOutputStream (setupFile)));
		writer.write(setup.toString());
		writer.close ();

		return true;
	}

	public ProcessBuilder createProcessBuilder (OSM2MapEditSetup setup) {
		File outputDir = new File(setup.getOutputDirectory());
		File setupFile = new File (outputDir, "osm2mates_setup.txt");

		ProcessBuilder builder = new ProcessBuilder (osmImportCommand, setupFile.getAbsolutePath());
		builder.redirectErrorStream(true);
		builder.directory(outputDir);
		return builder;
	}
}
