package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.Color;
import java.awt.Graphics;
import java.awt.image.BufferedImage;
import java.io.File;
import java.io.Serializable;
import java.util.ArrayList;

import javax.swing.ImageIcon;

public class IntsecCommon implements Serializable {
  private static final long serialVersionUID = 1L;
  private ArrayList<ImageIcon> _pLabelPixmap = new ArrayList<ImageIcon>(); // Label image
  
  public IntsecCommon() {
    for (int id = 0; id < Intsec.LPID_ALL; id++) {
      _pLabelPixmap.add(null);
    }
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_NORMAL, false, false, false),
        new ImageIcon("icon/intsec_normal.png"));
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_SELECT, false, false, false),
        new ImageIcon("icon/intsec_select.png"));
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_DEST, false, false, false),
        new ImageIcon("icon/intsec_dest.png"));
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_NORMAL, false, false, true),
        new ImageIcon("icon/intsec_clear_normal.png"));
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_SELECT, false, false, true),
        new ImageIcon("icon/intsec_clear_select.png"));
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_DEST, false, false, true),
        new ImageIcon("icon/intsec_clear_dest.png"));
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_NORMAL, true, false, false),
        new ImageIcon("icon/intsec_error_normal.png"));
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_SELECT, true, false, false),
        new ImageIcon("icon/intsec_error_select.png"));
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_DEST, true, false, false),
        new ImageIcon("icon/intsec_error_dest.png"));
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_NORMAL, true, false, true),
        new ImageIcon("icon/intsec_clear_error_normal.png"));
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_SELECT, true, false, true),
        new ImageIcon("icon/intsec_clear_error_select.png"));
    _pLabelPixmap.set(getLabelPixmapId(Intsec.INTSEC_LT_DEST, true, false, true),
        new ImageIcon("icon/intsec_clear_error_dest.png"));
    
    
    for (int id = 0; id < Intsec.LPID_ADD_DRAGPREV; id++) {
      // Convert ImageIcon to BufferedImage
      ImageIcon icon = _pLabelPixmap.get(id);
      waitUntilLoaded(icon);
      
      BufferedImage bufferedImage = new BufferedImage(icon.getIconWidth(), icon.getIconHeight(),
          BufferedImage.TYPE_INT_ARGB);
      Graphics g = bufferedImage.createGraphics();
      icon.paintIcon(null, g, 0, 0);
      
      // Add gray color effect
      g.setColor(new Color(127, 127, 127, 127));
      g.fillRect(0, 0, bufferedImage.getWidth(), bufferedImage.getHeight());
      g.dispose();
      
      // Keeps a value after conversion to ImageIcon
      _pLabelPixmap.set(id + Intsec.LPID_ADD_DRAGPREV, new ImageIcon(bufferedImage));
    }
  }
  
  /*
   * generate ImageObserver from path
   */
  public boolean isImagePathCorrect(String path) {
    return new File(path).isFile();
  }
  
  /**
   * wait until icon fully loaded
   */
  public boolean waitUntilLoaded(ImageIcon icon) {
    boolean isLoaded = false;
    int INVALID_SIZE = -1;
    while (icon.getIconWidth() == INVALID_SIZE && icon.getIconHeight() == INVALID_SIZE) {
      if (icon.getIconWidth() != INVALID_SIZE && icon.getIconHeight() != INVALID_SIZE) {
        isLoaded = true;
        break;
      }
    }
    return isLoaded;
  }
  
  /**
   * Equivalent to disposer
   */
  public void terminate() {
  }
  
  /**
   * Gets a label image
   * @param labelType
   * @return
   */
  public int getLabelPixmapId(int labelType) {
    return getLabelPixmapId(labelType, false, false);
  }
  
  public int getLabelPixmapId(int labelType, boolean error) {
    return getLabelPixmapId(labelType, error, false);
  }
  
  public int getLabelPixmapId(int labelType, boolean error, boolean dragPrev) {
    return getLabelPixmapId(labelType, error, dragPrev, MapEdit.app.getClearView());
  }
  
  public int getLabelPixmapId(int labelType, boolean error, boolean dragPrev, boolean clear) {
    int id = labelType;
    if (clear) id += Intsec.LPID_ADD_CLEAR;
    if (error) id += Intsec.LPID_ADD_ERROR;
    if (dragPrev) id += Intsec.LPID_ADD_DRAGPREV;
    // qDebug("IntsecCommon::getLabelPixmapId %d", id);
    return id;
  }
  
  /**
   * Gets an image label
   * @param labelPixmapId
   * @return
   */
  public ImageIcon getLabelPixmap(int labelPixmapId) {
    // Q_ASSERT(labelPixmapId >= 0 && labelPixmapId < (int)_pLabelPixmap.size());
    // Q_ASSERT(_pLabelPixmap[labelPixmapId] != NULL);
    return _pLabelPixmap.get(labelPixmapId);
  }
}
