package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import javax.swing.JDialog;
import javax.swing.JFrame;
import javax.swing.UIManager;
import javax.swing.UnsupportedLookAndFeelException;

@SuppressWarnings("serial")
public abstract class Dialog extends JDialog {
	public enum DialogCode { Accepted, Rejected };
	private DialogCode _result = DialogCode.Rejected;
	public Dialog(JFrame parent, String title) {
		super(parent, title);
		setModalityType(JDialog.ModalityType.APPLICATION_MODAL);
		
    	try {
			UIManager.setLookAndFeel(UIManager.getSystemLookAndFeelClassName());
		} catch (ClassNotFoundException e) {
			e.printStackTrace();
		} catch (InstantiationException e) {
			e.printStackTrace();
		} catch (IllegalAccessException e) {
			e.printStackTrace();
		} catch (UnsupportedLookAndFeelException e) {
			e.printStackTrace();
		}
	}
	public DialogCode exec() {
		setVisible(true);
		return _result;
	}
	protected void done(DialogCode code){
		_result = code;
		setVisible(false);
		dispose();
	}
}
