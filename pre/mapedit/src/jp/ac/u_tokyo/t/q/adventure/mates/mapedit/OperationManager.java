package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.util.Deque;
import java.util.HashSet;
import java.util.LinkedList;
import java.util.Set;
import java.util.function.BooleanSupplier;

/**
 * manage undo/redo operations.
 *
 * This class manages 2 lists of "Operation".
 *
 * "Opeartion" class is modeled 1 data changing operation by user interaction,
 * and an operation consists of some "Task"s.
 * For example, when an operation remove exist road, this operation contains thw following tasks:
 *  1-N) detach road from all (1-N) intersections that road attached.
 *  N+1) remove road from road list.
 */
public class OperationManager {
	private static OperationManager instance = null;

	public static OperationManager getInstance() {
		if (instance == null) {
			instance = new OperationManager();
		}
		return instance;
	}

	/**
	 * stack of finished operations.
	 */
	private Deque<Operation> undoableOperationList;

	/**
	 * stack of undoed opeartions.
	 * if new operation is finished, this list has to make clear!
	 */
	private Deque<Operation> redoableOperationList;

	/**
	 * list of opeartion event listeners.
	 */
	private Set<OperationEventListener> listeners;

	/**
	 * currently doing operation.
	 */
	private Operation currentOperation = null;

	protected OperationManager() {
		undoableOperationList = new LinkedList<Operation>();
		redoableOperationList = new LinkedList<Operation>();

		listeners = new HashSet<OperationEventListener>();
	}

	public void addOperationEventListener (OperationEventListener listener) {
		if (!listeners.contains(listener)) {
			listeners.add(listener);
		}
	}

	public void removeOperationEventListener (OperationEventListener listener) {
		if (listeners.contains(listener)) {
			listeners.remove(listener);
		}
	}

	// Building a candidate map must not append tasks to an unfinished edit.
	boolean withoutRecording(BooleanSupplier action) {
		Operation pending = currentOperation;
		currentOperation = null;
		try {
			return action.getAsBoolean();
		} finally {
			currentOperation = pending;
		}
	}

	public void clear() {
		currentOperation = null;
		undoableOperationList.clear();
		redoableOperationList.clear();

		for (OperationEventListener listener : listeners) {
			listener.updateOperationManager();
		}
	}

	/**
	 * finalize current operation and stack it to undoable operation list.
	 * if current operation has no available tasks, this operation is ignored(=disposed).
	 */
	public void finishOperation() {
		if (currentOperation != null) {
			if (currentOperation.hasTask()) {
				currentOperation.setFixed();
				undoableOperationList.addLast(currentOperation);
				redoableOperationList.clear();

				for (OperationEventListener listener : listeners) {
					listener.updateOperationManager();
				}
			}
			currentOperation = null;
		}
	}

	/**
	 * dispose current operation.
	 * disposed operation is not stcked to undoable operation list.
	 */
	public void cancelOperation() {
		cancelOperation (true);
	}

	public void cancelOperation(boolean requireRecoverTasks) {
		if (requireRecoverTasks) {
			if (currentOperation != null) {
				currentOperation.undo();
			}
		}
		currentOperation = null;
	}

	/**
	 * clear undo/redo operation list.
	 * this method will be called after file load.
	 */
	public void clearOpeartionList() {
		undoableOperationList.clear();
		redoableOperationList.clear();
		currentOperation = null;

		for (OperationEventListener listener : listeners) {
			listener.updateOperationManager();
		}

	}

	/**
	 * check undoable opeartion exists.
	 */
	public boolean isUndoable() {
		return !undoableOperationList.isEmpty();
	}

	/**
	 * check redoable opeartion exists.
	 */
	public boolean isRedoable() {
		return !redoableOperationList.isEmpty();
	}

	/**
	 * ceate new operation. exist opeeration is finalized and stacked to operation list.
	 */
	public void startOperation() {
		startOperation(true, "");
	}

	/**
	 * ceate new operation. exist opeeration is finalized and stacked to operation list.
	 */
	public void startOperation(String name) {
		startOperation(true, name);
	}

	/**
	 * ceate new operation. exist opeeration is finalized and stacked to operation list.
	 */
	public void startOperation(boolean finalizeCurrentOperation) {
		startOperation(finalizeCurrentOperation, "");
	}

	/**
	 * ceate new operation. exist opeeration is finalized and stacked to operation list.
	 */
	public void startOperation(boolean finalizeCurrentOperation, String name) {
		if (finalizeCurrentOperation) {
			finishOperation();
		} else {
			cancelOperation();
		}
		currentOperation = new Operation(name);
	}

	/**
	 * add task to current operation.
	 */
	public Task addTask(Task task) {
		if (currentOperation != null) {
			currentOperation.addTask(task);
		}
		return task;
	}

	/**
	 * undo latest operation.
	 * @throw OperationException some error occured in undoing.
	 */
	public void undo() throws OperationException {
		finishOperation();

		// if current opration has no tasks -> this operation is invalid.
		if (undoableOperationList.isEmpty()) {
			return;
		}

		Operation op = undoableOperationList.pollLast();
		try {
			op.undo();
		} catch (OperationException e) {
			if (e.isRecoverable()) {
				// enable retry undo... meanless??
				undoableOperationList.addLast(op);
			}
			throw e;
		}

		redoableOperationList.addLast(op);

		for (OperationEventListener listener : listeners) {
			listener.updateOperationManager();
		}
	}

	/**
	 * redo latest undoed operation.
	 * @throw OperationException some error occured in undoing.
	 */
	public void redo() throws OperationException {
		cancelOperation();

		if (redoableOperationList.isEmpty()) {
			return;
		}

		Operation op = redoableOperationList.pollLast();
		try {
			op.redo();
		} catch (OperationException e) {
			if (e.isRecoverable()) {
				// enable retry redo... meanless??
				redoableOperationList.addLast(op);
			}
			throw e;
		}

		undoableOperationList.addLast(op);

		for (OperationEventListener listener : listeners) {
			listener.updateOperationManager();
		}
	}
}
