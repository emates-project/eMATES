package jp.ac.u_tokyo.t.q.adventure.mates.mapedit.resource;

import java.util.Locale;
import java.util.ResourceBundle;
import java.util.logging.Logger;

/**
 * Class for resource management
 */
public class ResourceManager {
  /**
   * String indicating a path where resource files exist at.
   */
  private static final String PATH_RESOURCE = "jp.ac.u_tokyo.t.q.adventure.mates.mapedit.resource.resource";
//  /**
//   * String indicating a path where build number file exists at.
//   */
//  private static final String PATH_BUILD_NUMBER = "jp.ac.u_tokyo.t.q.adventure.mates.mapedit.resource.buildNumber";
  /**
   * Object for singleton.
   */
  private static ResourceManager _instance;
//  /**
//   * Object to read/manage resource (for build number).
//   */
//  private ResourceBundle _bundleBuildNumber;
  /**
   * Object to read/manage resource.
   */
  private ResourceBundle _bundle;
  /**
   * Log handling object
   */
  static private Logger _logger = Logger.getLogger(ResourceManager.class.getName());

  /**
   * Constructor for singleton.
   */
  private ResourceManager() {
   // _logger.setLevel(Level.SEVERE);
    Locale locale = Locale.getDefault();
    try {
      _bundle = ResourceBundle.getBundle(PATH_RESOURCE, locale);
    } catch (Exception e) {
      _logger.warning("Bundle not found for base name " + PATH_RESOURCE + " , locale " + locale);
    }
//    try {
//      _bundleBuildNumber = ResourceBundle.getBundle(PATH_BUILD_NUMBER, locale);
//    } catch (Exception e) {
//      _logger.warning("Bundle not found for base name " + PATH_BUILD_NUMBER + " , locale " + locale);
//    }
  }

  /**
   * Returns ResourceManager object. If it is first time to be called, creates object.
   * @return ResourceManager singleton object
   */
  public static ResourceManager getInstance() {
    if (_instance == null) {
      _instance = new ResourceManager();
    }
    return _instance;
  }

  /**
   * Get resource string that correspond to the key string.
   * If there is no resource string that correspond to the key string, return key string.
   * @param key key string.
   * @return resource string that correspond to the key string.
   */
  public String getString(String key) {
    String value = null;
    if (key == null) {
      value = "";
    } else {
      boolean flgExistValue = false;
//      if (flgExistValue == false) {
//        try {
//          value = _bundleBuildNumber.getString(key);
//          flgExistValue = true;
//        } catch (Exception e) {
//          flgExistValue = false;
//        }
//      }
      if (flgExistValue == false) {
        try {
          value = _bundle.getString(key);
          flgExistValue = true;
        } catch (Exception e) {
          flgExistValue = false;
        }
      }
      if (flgExistValue == false) {
        if (value == null) {
          value = key;
        }
      }
    }
    return value;
  }

}