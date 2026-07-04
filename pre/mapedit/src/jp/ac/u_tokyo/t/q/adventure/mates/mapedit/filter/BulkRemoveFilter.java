package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.filter;

import java.util.Collection;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;

public class BulkRemoveFilter {
	/**
	 * This method DOES NOT manage operation transaction for undo/redo.
	 * Caller MUST manage operation transaction.
	 *
	 * @param map
	 * @param intsecs
	 * @param roads
	 */
	public void bulkRemove (Map map, Collection<Intsec> intsecs, Collection<Road> roads) {
		for (Road road : roads) {
			map.deleteRoad(road.getRoadId());
		}
		for (Intsec intsec : intsecs) {
			map.deleteIntsec(intsec.getIntsecId());
		}
	}
}
