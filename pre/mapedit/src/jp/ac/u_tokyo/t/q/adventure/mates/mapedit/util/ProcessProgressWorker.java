package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.util;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutionException;
import java.util.logging.Logger;

import javax.swing.SwingWorker;

// @see https://nowokay.hatenablog.com/entry/20081207/1228644742

public class ProcessProgressWorker extends SwingWorker<Integer, List<String>> {
	private static Logger log = Logger.getLogger(ProcessProgressWorker.class.getName());

	protected static final int SLEEP_MS = 100;
	protected static final int RESULT_ABORT = -1;

	protected ProcessBuilder processBuilder;
	protected ProcessProgressObserver observer;

	public ProcessProgressWorker(ProcessBuilder processBuilder, ProcessProgressObserver dialog) {
		this.processBuilder = processBuilder;
		this.observer = dialog;
	}

	@Override
	protected Integer doInBackground() throws Exception {
		Process process = processBuilder.start();
		BufferedReader reader = new BufferedReader(new InputStreamReader(process.getInputStream()));

		do {
			Thread.sleep(SLEEP_MS);

			List<String> lines = new ArrayList<>();
			while (reader.ready()) {
				String line = reader.readLine();

				//log.info(line);

				lines.add(line);
			}
			publish(lines);

			if (observer.isAborted()) {
				process.destroy();
				return RESULT_ABORT;
			}
		} while (process.isAlive());

		return process.exitValue();
	}

	@Override
	protected void process(List<List<String>> messages) {
		List<String> gathered = new ArrayList<>();
		for (List<String> list : messages) {
			gathered.addAll(list);
		}
		observer.addMessages(gathered);
	}

	@Override
	protected void done() {
		ProcessProgressObserver.Status status = ProcessProgressObserver.Status.FAILED;
		try {
			int result = get();
			if (result == 0) {
				status = ProcessProgressObserver.Status.SUCCEEDED;
			}
		} catch (InterruptedException e) {
			// TODO addMessage()
			e.printStackTrace();
		} catch (ExecutionException e) {
			// TODO addMessage()
			e.printStackTrace();
		}
		observer.setStatus(status);
	}
}
