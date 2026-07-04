package jp.ac.u_tokyo.t.q.adventure.mates.util;

import java.io.File;

import javax.swing.filechooser.FileFilter;

/**
 * ファイル拡張子のフィルタ処理クラス
 */
public class ExtensionFileFilter extends FileFilter {
  private static final String SPLITTER_FOR_EXTENSIONS = ",";
  private static final String EXPRESSION_WILD_CARD1 = "*";
  private static final String EXPRESSION_WILD_CARD2 = "*.*";
  
  /**
   * 拡張子の文字列
   */
  private String[] _extensions;
  /**
   * ファイル拡張子の説明
   */
  private String _description;
  /**
   * trueのとき大文字/小文字を無視する
   */
  private boolean _toIgnoreCase;
  /**
   * trueのときディレクトリを許容する
   */
  private boolean _toAllowDirs;
  /**
   * trueのとき全てのファイルを許容する
   */
  private boolean _toAllowAllFiles;
  /**
   * 拡張子がひとつだけ設定されているときはその拡張子、
   * それ以外はnull
   */
  private String _extension;
  
  public ExtensionFileFilter() {
    init();
  }
  
  /**
   * @param toAllowDirs trueのときディレクトリを許容する
   */
  public ExtensionFileFilter(boolean toAllowDirs) {
    init();
    _toAllowDirs = toAllowDirs;
  }
  
  private void init() {
    _extensions = null;
    _extension = null;
    _toIgnoreCase = true;
    _toAllowDirs = false;
    _toAllowAllFiles = false;
  }
  
  public String getDescription() {
    return _description;
  }
  
  /**
   * 拡張子を補完する際に用いる文字列
   * @return 拡張子の文字列
   */
  public String getExtension() {
    return _extension;
  }
  
  public void setDescription(String description) {
    _description = description;
  }
  
  public static String getExtension(File file) {
    return getExtension(file.getName());
  }
  
  public static String getExtension(String fileName) {
    String ext = "";
    if (fileName != null) {
      int i = fileName.lastIndexOf(Common.DOT);
      
      if (i > 0 && i < fileName.length() - 1) {
        ext = fileName.substring(i + 1);
      }
    }
    
    return ext;
  }
  
  /**
   * 拡張子をセットする(ピリオド"."は含まない)
   * @param ext 拡張子の文字列
   * @param toIgnoreCase trueのとき大文字/小文字を無視する
   */
  public void setExtensions(String ext, boolean toIgnoreCase) {
    if (ext != null) {
      int tmpIndex = ext.indexOf(SPLITTER_FOR_EXTENSIONS);
      if (tmpIndex >= 0) {
        _extensions = ext.split(SPLITTER_FOR_EXTENSIONS);
      } else {
        _extensions = new String[1];
        _extensions[0] = ext;
      }
      if (_extensions != null && _extensions.length == 1) {
        _extension = _extensions[0];
      }
    }
    
    _toIgnoreCase = toIgnoreCase;
    
    if (ext != null && (ext.equals(EXPRESSION_WILD_CARD1) || ext.equals(EXPRESSION_WILD_CARD2))) {
      _toAllowAllFiles = true;
    }
  }
  
  /**
   * 引数で渡されたファイルを許容する場合trueを返す
   * @return toAccept 許容するファイルの場合trueを返す
   */
  public boolean accept(File file) {
    if (file == null) {
      return false;
    }
    
    if (file.isDirectory()) {
      return _toAllowDirs;
    }
    
    if (_toAllowAllFiles) {
      return true;
    }
    
    String tmpExt = getExtension(file);
    if (_extensions != null && _extensions.length > 0) {
      for (int i = 0; i < _extensions.length; i++) {
        if (_toIgnoreCase) {
          if (_extensions[i].equalsIgnoreCase(tmpExt)) {
            return true;
          }
        } else {
          if (_extensions[i].equals(tmpExt)) {
            return true;
          }
        }
      }
    }
    return false;
  }
}
