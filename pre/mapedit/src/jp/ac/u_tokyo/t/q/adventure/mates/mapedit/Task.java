package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

/**
 * unit of data modification includes:
 *   - set value to a variable.
 *   - insert data to a collection(list, map, etc...)
 *   - remove data from a collection(list, map, etc...)
 *
 *   If some errors occur in redo()/undo(), throw subclass of TaskException.
 *
 * @author yodo
 *
 */
public interface Task {
	void redo();
	void undo();
}
