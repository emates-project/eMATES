package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Dialog;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.TestDataDialog;

public class TestDataDialogTestRunner {

	/**
	 * @param args
	 */
	public static void main(String[] args) {
		TestDataDialog dialog = new TestDataDialog(null);
		dialog.init();		
		dialog.setLocationRelativeTo(null);
		if(dialog.exec() == Dialog.DialogCode.Accepted){
			System.out.println("Accepted");
		}else{
			System.out.println("Rejected");
		}
	}

}
