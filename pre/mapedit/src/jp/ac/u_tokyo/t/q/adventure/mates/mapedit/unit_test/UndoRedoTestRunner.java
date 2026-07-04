package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.unit_test;

import java.awt.BorderLayout;
import java.awt.Container;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.ObjectInputStream;
import java.io.ObjectOutputStream;

import javax.swing.JButton;
import javax.swing.JFrame;
import javax.swing.JPanel;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MainWindow;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.Map;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapEdit;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.MapFrame;

public class UndoRedoTestRunner {
  private static Object deepCopy(Object obj) throws IOException, ClassNotFoundException {
    ByteArrayOutputStream baos = new ByteArrayOutputStream();
    ObjectOutputStream oos = new ObjectOutputStream(baos);
    oos.writeObject(obj);
    byte[] buf = baos.toByteArray();
    ByteArrayInputStream bais = new ByteArrayInputStream(buf);
    ObjectInputStream ois = new ObjectInputStream(bais);
    return ois.readObject();
  }
  
  public static void main(String[] args) {
    MainWindow mainWindow = new MainWindow(null);
    MapFrame mapFrame = new MapFrame();
    Map map = new Map();
    
    MapEdit.app.init(mainWindow, mapFrame, map);
    mainWindow.setCentralWidget(mapFrame);
    mainWindow.init();
    map.init();
    mainWindow.setVisible(true);
    
    class SubWindow extends JFrame implements ActionListener {
      private static final long serialVersionUID = 1L;
      Map _map;
      
      SubWindow() {
        saveCurrentMap();
        setWindow();
      }
      
      void setWindow() {
        JPanel panel = new JPanel();
        JButton saveButton = new JButton("save");
        JButton checkButton = new JButton("check");
        Container contentPane = getContentPane();
        
        saveButton.addActionListener(this);
        saveButton.setActionCommand("save");
        checkButton.addActionListener(this);
        checkButton.setActionCommand("check");
        panel.add(saveButton);
        panel.add(checkButton);
        contentPane.add(panel, BorderLayout.CENTER);
        setSize(200, 50);
      }
      
      void saveCurrentMap() {
        try {
          _map = (Map) deepCopy(map);
        } catch (ClassNotFoundException | IOException e) {
          e.printStackTrace();
        }
      }
      
      @Override
      public void actionPerformed(ActionEvent event) {
        switch (event.getActionCommand()) {
        case "save":
          saveCurrentMap();
          System.out.println("save");
          break;
        case "check":
          System.out.println("check: " + _map.equals(map));
          break;
        default:
          break;
        }
      }
    }
    ;
    SubWindow subWindow = new SubWindow();
    subWindow.setVisible(true);
  }
}
