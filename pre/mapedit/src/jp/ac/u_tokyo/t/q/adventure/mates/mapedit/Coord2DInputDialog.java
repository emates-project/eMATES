package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.BorderLayout;
import java.awt.GridLayout;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;

import javax.swing.JButton;
import javax.swing.JDialog;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JPanel;
import javax.swing.JTextField;
import javax.swing.UIManager;
import javax.swing.UnsupportedLookAndFeelException;
import javax.swing.border.EmptyBorder;

public class Coord2DInputDialog extends JDialog implements ActionListener {

	private JTextField _xTextField = new JTextField();
	private JTextField _yTextField = new JTextField();
	private JButton _okButton = new JButton("OK");
	private JButton _cancelButton = new JButton("Cancel");

	private double[] _result = null;

	public Coord2DInputDialog(JFrame parent, String title, double x, double y) {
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

		setDefaultCloseOperation(DISPOSE_ON_CLOSE);

		JPanel mainPanel = new JPanel(new GridLayout(2, 2));
		mainPanel.setBorder(new EmptyBorder(5, 5, 5, 5));
		mainPanel.add(new JLabel("X"));
		mainPanel.add(_xTextField);
		mainPanel.add(new JLabel("Y"));
		mainPanel.add(_yTextField);
		_xTextField.setText(Double.toString(x));
		_yTextField.setText(Double.toString(y));

		JPanel buttonPanel = new JPanel();
		buttonPanel.add(_okButton);
		buttonPanel.add(_cancelButton);
		_okButton.addActionListener(this);
		_cancelButton.addActionListener(this);

		setResizable(false);
		setLayout(new BorderLayout());
		add(mainPanel, BorderLayout.CENTER);
		add(buttonPanel, BorderLayout.SOUTH);

		pack();
		setLocationRelativeTo(parent);
	}

	/**
	 * Show dialog and waiting user to close dialog
	 * @return (x, y). if canceled or illegal value input, return null
	 */
	public double[] exec() {
		setVisible(true);
		return _result;
	}

	private void done(boolean isAccepted){
		if(isAccepted) {
			try {
				_result = new double[2];
				_result[0] = Double.parseDouble(_xTextField.getText());
				_result[1] = Double.parseDouble(_yTextField.getText());
			} catch (NumberFormatException ex) {
				_result = null;
			}
		}else {
			_result = null;
		}

		setVisible(false);
		dispose();
	}

	@Override
	public void actionPerformed(ActionEvent e) {
		if(e.getSource() == _okButton){
			done(true);
		}else if(e.getSource() == _cancelButton){
			done(false);
		}
	}

	public static void main(String[] args) {
		Coord2DInputDialog dialog = new Coord2DInputDialog(null, "Test", 2, 3);
		double[] result = dialog. exec();
		if(result!=null) {
			System.out.println(result[0] + ", " + result[1]);
		}else {
			System.out.println("Canceled");
		}
	}
}
