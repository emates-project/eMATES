package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

public class AmuVector {
	/** x component of a vector*/
	private double _x;

	/** y component of a vector*/
	private double _y;

	/** z component of a vector*/
	private double _z;
	    
	public AmuVector(){}
	
    /** 
     * @brief Make vector from 3 components
     * @param[in] x component of a vector
     * @param[in] y component of a vector
     * @param[in] z component of a vector
     */
	public AmuVector(double x, double y, double z)
	{
	  _x = x;
	  _y = y;
	  _z = z;
	}
	
	public void setXYZ(double x, double y, double z)
	{
	  _x = x;
	  _y = y;
	  _z = z;
	}
	
	public double x()
	{
	  return _x;
	}

	
	public double y()
	{
	  return _y;
	}

	public double z()
	{
	  return _z;
	}
	
	public double calcAngle(final AmuVector crV)
	{
	  // Calculates sin from cross-product and cos from inner-product. Then calculate the angle from atan2.
	  // Calculates how much angle should crV be rotated to overlap.
	  double x0 = _x;
	  double y0 = _y;
	  double z0 = _z;
	  double x1 = crV.x();
	  double y1 = crV.y();
	  double z1 = crV.z();

	  // This algorithm has not tested sufficient in 3d case. So if there is problem, check following codes.
	  double c = calcScalar(crV);
	  AmuVector cross = new AmuVector(y1*z0-y0*z1, z1*x0-z0*x1, x1*y0-x0*y1);
	  double s = cross.size();
	  double theta = Math.atan2(s, c);
	  // Calculates a inner-product of cross-product direction and view direction (0,0,1)
	  double dir = cross.calcScalar(new AmuVector(0,0,1));
	  if (dir<0)
	    theta *= -1;
	  return theta;
	}
	
	public double size()
	{
	  return Math.sqrt(_x * _x + _y * _y + _z * _z);
	}	
	
	public double calcScalar(final AmuVector crV)
	{
	  double x,y,z;
	  x = this.x() * crV.x();
	  y = this.y() * crV.y();
	  z = this.z() * crV.z();
	  return x + y + z;
	}
}
