package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import javax.swing.JOptionPane;
import javax.swing.UIManager;
import javax.swing.UnsupportedLookAndFeelException;

public class MapEdit {
	public static App app = new App();
	
    public static void main(String[] args) {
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
    	
		MainWindow mw = new MainWindow(null);
		MapFrame mf = new MapFrame();
		Map m = new Map();
        
		String path = null;
		StringBuilder sb = new StringBuilder();
		sb.append("Usage: mapedit [-p <Path>] \n\n");
		sb.append("parametor error :\nmapedit ");
		for(int i = 0; i < args.length; i++)
            sb.append(args[i]);
	    if (args.length == 2 && args[0].equals("-p"))
	        path = args[1];
	    else if (args.length != 0)
	    	JOptionPane.showMessageDialog(null, MainWindow.tr(sb.toString()), MainWindow.tr("mapedit"), JOptionPane.WARNING_MESSAGE);
		
		app.init(mw, mf, m);
		mw.setCentralWidget(mf);
		mw.init();
		m.init();
		mw.setVisible(true);
		if(path != null)
			mw.fileOpen(path);
    }
}
