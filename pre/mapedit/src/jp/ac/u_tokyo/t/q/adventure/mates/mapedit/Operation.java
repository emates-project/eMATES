package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.util.ArrayList;
import java.util.List;
import java.util.logging.Level;
import java.util.logging.Logger;

/**
 * Collection of Tasks.
 *
 * @author yodo
 *
 */
public class Operation {
	private static Logger log = Logger.getLogger(Operation.class.getCanonicalName());

	protected String name;
	protected List<Task> taskList;
	protected boolean fixed;

	public static Task EMPTY_TASK;
	static {
		EMPTY_TASK = new Task() {
			public void redo() {
			}

			public void undo() {
			}
		};
	}

	public Operation() {
		this("");
	}

	public Operation(String name) {
		this.name = name;
		this.taskList = new ArrayList<Task>();
		this.fixed = false;
	}

	public String getName() {
		return name;
	}

	public boolean hasTask() {
		return !taskList.isEmpty();
	}

	public boolean isFixed() {
		return fixed;
	}

	public void setFixed() {
		fixed = true;
	}

	public Task addTask(Task newTask) {
		if (!fixed) {
			// valid task -> return itself to execute.
			taskList.add(newTask);
			return newTask;
		}
		// invalid task -> return empty task to prevent to change something.
		return EMPTY_TASK;
	}

	public void undo() throws OperationException {
		if (!fixed) {
			setFixed();
		}

		if (log.isLoggable(Level.FINE)) {
			log.fine("Start undo for " + name);
		}

		int failedTaskIndex = taskList.size();
		TaskException undoException = null;
		TaskException redoException = null;

		// undo tasks
		for (int iTask = taskList.size() - 1; iTask >= 0; iTask--) {
			try {
				Task task = taskList.get(iTask);

				if (log.isLoggable(Level.FINE)) {
					log.fine("undo " + task.getClass().getSimpleName());
				}

				task.undo();
			} catch (TaskException e) {
				failedTaskIndex = iTask;
				undoException = e;
			}

			// undo failed!!
			if (undoException != null) {
				break;
			}
		}

		// undo failed! -> recover undo
		if (undoException != null) {
			for (int iTask = failedTaskIndex; iTask < taskList.size(); iTask++) {
				try {
					taskList.get(iTask).redo();
				} catch (TaskException e) {
					redoException = e;
				}

				if (redoException != null) {
					break;
				}
			}
		}

		// throw exception!!
		if (undoException != null) {
			OperationException ex = new OperationException(this, undoException);

			if (redoException != null) {
				ex.setSubcause (redoException);
			}
			throw ex;
		}

		return;
	}

	public void redo() throws OperationException {
		if (!fixed) {
			setFixed();
		}

		if (log.isLoggable(Level.FINE)) {
			log.fine("Start redo for " + name);
		}

		int failedTaskIndex = -1;
		TaskException undoException = null;
		TaskException redoException = null;

		// redo tasks
		for (int iTask = 0; iTask < taskList.size(); iTask++) {
			try {
				Task task = taskList.get(iTask);

				if (log.isLoggable(Level.FINE)) {
					log.fine("redo " + task.getClass().getSimpleName());
				}

				task.redo();
			} catch (TaskException e) {
				failedTaskIndex = iTask;
				redoException = e;
			}

			// redo failed!!
			if (redoException != null) {
				break;
			}
		}

		// redo failed! -> recover redo
		if (redoException != null) {
			for (int iTask = failedTaskIndex; iTask >= 0; iTask--) {
				try {
					Task task = taskList.get(iTask);
					task.undo();
				} catch (TaskException e) {
					undoException = e;
				}

				if (undoException != null) {
					break;
				}
			}
		}

		// throw exception!!
		if (redoException != null) {
			OperationException ex = new OperationException(this, redoException);

			if (undoException != null) {
				ex.setSubcause (undoException);
			}
			throw ex;
		}

		return;
	}
}
