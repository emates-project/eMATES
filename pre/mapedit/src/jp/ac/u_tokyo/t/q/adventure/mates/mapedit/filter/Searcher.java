package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.filter;

import java.util.Collection;
import java.util.HashSet;
import java.util.Set;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;

public interface Searcher {
	class Result {
		protected Set<Intsec> intsecsToRemove;
		protected Set<Road> roadsToRemove;
		protected Set<Intsec> intsecsToAdd;
    protected Set<Road> roadsToAdd;

		public Result () {
			intsecsToRemove = new HashSet<>();
			roadsToRemove = new HashSet<>();
			intsecsToAdd = new HashSet<>();
      roadsToAdd = new HashSet<>();
		}

		public void clear() {
			intsecsToRemove.clear();
			roadsToRemove.clear();
			intsecsToAdd.clear();
      roadsToAdd.clear();
		}

		public void addIntsecsToRemove(Collection<Intsec> intsecs) {
			this.intsecsToRemove.addAll(intsecs);
		}

		public void addRoadsToRemove(Collection<Road> roads) {
			this.roadsToRemove.addAll(roads);
		}
		
		public void addIntsecsToAdd(Collection<Intsec> intsecs) {
      this.intsecsToAdd.addAll(intsecs);
    }

    public void addRoadsToAdd(Collection<Road> roads) {
      this.roadsToAdd.addAll(roads);
    }

		public boolean hasIntsecsToRemove () {
			return !intsecsToRemove.isEmpty();
		}

		public boolean hasRoadsToRemove() {
			return !roadsToRemove.isEmpty();
		}
		
		public boolean hasIntsecsToAdd () {
      return !intsecsToAdd.isEmpty();
    }

    public boolean hasRoadsToAdd() {
      return !roadsToAdd.isEmpty();
    }
		
		public int getNumIntsecsToRemove() {
			int nIntsecs = intsecsToRemove.size();
			return nIntsecs;
		}

		public int getNumRoadsToRemove() {
			int nRoads = roadsToRemove.size();
			return nRoads;
		}
		
		public int getNumIntsecsToAdd() {
      int nIntsecs = intsecsToAdd.size();
      return nIntsecs;
    }

    public int getNumRoadsToAdd() {
      int nRoads = roadsToAdd.size();
      return nRoads;
    }

		public Set<Intsec> getIntsecsToRemove() {
			return intsecsToRemove;
		}

		public Set<Road> getRoadsToRemove() {
			return roadsToRemove;
		}
		
		public Set<Intsec> getIntsecsToAdd() {
      return intsecsToAdd;
    }

    public Set<Road> getRoadsToAdd() {
      return roadsToAdd;
    }
	}

	public void search () throws SearchException;
	public Result getResult ();
	public void update();
}
