package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import javax.swing.JFrame;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Dialog;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.IntsecDialog;

public class IntsecDialogTestRunner {
	public static void main(String[] args) {
		IntsecDialog dialog = new IntsecDialog(new JFrame());
		dialog.setLocationRelativeTo(null);
		if(dialog.exec() == Dialog.DialogCode.Accepted){
			System.out.println("Accepted");
		}else{
			System.out.println("Rejected");
		}
	}
}
