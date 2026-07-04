package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.util.ArrayList;
import java.util.List;

public class IntsecDirection {
	private List<String> _lines = new ArrayList<String>();
	
	public IntsecDirection() {}
	
	public IntsecDirection(IntsecDirection intsecDirection) {
		if(intsecDirection==null) {
			return;
		}
		this._lines = new ArrayList<String>(intsecDirection._lines);
	}
	
	public void addDirection(String line) {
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
