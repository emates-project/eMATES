package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Dialog;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.IntsecShapeDialog;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Road;

public class IntsecShapeDialogTestRunner {
	public static void main(String[] args) {
		Intsec intsec1 = new Intsec(0);
		intsec1.setMapPos(0, 0, 0);

		Intsec intsec2 = new Intsec(2);
		intsec2.setMapPos(100, 100, 0);

		Road road1 = new Road(0, intsec1, intsec2);
		intsec1.addRoad(intsec2.getIntsecId(), road1);
		intsec2.addRoad(intsec1.getIntsecId(), road1);

		IntsecShapeDialog dialog = new IntsecShapeDialog(null);
		dialog.init(intsec1.makeIntsecShape(), intsec1.getIntsecId());
		if (dialog.exec() == Dialog.DialogCode.Accepted) {
			System.out.println("Accepted");
		}else{
			System.out.println("Rejected");
		}
	}
}
