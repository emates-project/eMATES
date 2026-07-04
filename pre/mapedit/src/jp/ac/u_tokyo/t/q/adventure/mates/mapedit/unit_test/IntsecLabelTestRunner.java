package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import java.awt.GridLayout;

import javax.swing.JFrame;
import javax.swing.JPanel;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Intsec;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.IntsecCommon;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.IntsecLabel;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MainWindow;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapEdit;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapFrame;


@SuppressWarnings("serial")
public class IntsecLabelTestRunner extends JFrame {
	public static void main(String[] args) {
		IntsecLabelTestRunner test = new IntsecLabelTestRunner(null);
		test.setBounds(0, 0, 200, 200);
		test.setVisible(true);
	}

	public IntsecLabelTestRunner(JFrame parent) {
		super("IntsecLabelTest");
		setDefaultCloseOperation(JFrame.EXIT_ON_CLOSE);
		
		// Make mapedit because IntSecLabel refer to map object implicitly.
		MainWindow mainWindow = new MainWindow(null);
		MapFrame mapFrame = new MapFrame();
		Map map = new Map();
		MapEdit.app.init(mainWindow, mapFrame, map);
		mainWindow.setCentralWidget(mapFrame);
		mainWindow.init();
		map.init();
		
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
		
		JPanel panel = new JPanel();
		
		for(int id : ids){
			System.out.println(id);
			IntsecLabel label = new IntsecLabel(id);
			this.add(label);
			label.setLabelPixmap(Intsec.INTSEC_LT_NORMAL);
			panel.add(label);
		}
		
		getContentPane().add(panel);
		
		pack();
	}
}
