package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.util.ArrayList;
import java.util.List;

public class IntsecLanes {
	private List<String> _lines = new ArrayList<String>();
	
	public IntsecLanes() {}
	
	public IntsecLanes(IntsecLanes intsecLanes) {
		if(intsecLanes==null) {
			return;
		}
		this._lines = new ArrayList<String>(intsecLanes._lines);
	}
	
	public void addLaneConnectivity(String line) {
		_lines.add(line);
	}
	
	@Override
	public String toString() {
		final String SEP = System.lineSeparator();
		String lines = "";
		for(String l : _lines) {
			lines += (l + SEP);
		}
		return lines;
	}
}
