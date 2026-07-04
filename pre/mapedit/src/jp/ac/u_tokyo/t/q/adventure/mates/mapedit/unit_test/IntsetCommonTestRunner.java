package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import java.awt.GridLayout;

import javax.swing.ImageIcon;
import javax.swing.JFrame;
import javax.swing.JLabel;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.IntsecCommon;


@SuppressWarnings("serial")
public class IntsetCommonTestRunner extends JFrame {
	public static void main(String[] args) {
		IntsetCommonTestRunner test = new IntsetCommonTestRunner(null);
		test.setBounds(0, 0, 200, 200);
		test.setVisible(true);
	}

	public IntsetCommonTestRunner(JFrame parent) {
		super("IntsetCommonTest");
		setDefaultCloseOperation(JFrame.EXIT_ON_CLOSE);
		IntsecCommon intsecCommon = new IntsecCommon();
		setLayout(new GridLayout(4, 6));
		int ids[] = {
				intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_NORMAL, false, false, false),
		        intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_SELECT, false, false, false),
		        intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_DEST,   false, false, false),
		        
		        intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_NORMAL, false, false, true),
		        intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_SELECT, false, false, true),
		        intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_DEST,   false, false, true),
		        
		        intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_NORMAL, true, false, false),
		        intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_SELECT, true, false, false),
		        intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_DEST,   true, false, false),
		        
		        intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_NORMAL, true, false, true),
		        intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_SELECT, true, false, true),
		        intsecCommon.getLabelPixmapId(Intsec.INTSEC_LT_DEST,   true, false, true)
		};
		for(int id : ids){
			ImageIcon image = intsecCommon.getLabelPixmap(id);
			add(new JLabel(image));	
			ImageIcon imageNext = intsecCommon.getLabelPixmap(id + Intsec.LPID_ADD_DRAGPREV);
			add(new JLabel(imageNext));
		}
		pack();
	}
}
