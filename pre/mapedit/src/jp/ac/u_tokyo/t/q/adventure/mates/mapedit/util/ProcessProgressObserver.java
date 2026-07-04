package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.util;

import java.util.List;

public interface ProcessProgressObserver {
	public enum Status {
		READY,
		RUNNING,
		SUCCEEDED,
		FAILED,
		ABORTED
	};

	boolean isAborted();
	void addMessages(List<String> messages);
	void setStatus (Status status);
}
