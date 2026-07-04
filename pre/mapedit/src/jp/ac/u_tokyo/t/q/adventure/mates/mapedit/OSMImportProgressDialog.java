package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

import java.awt.BorderLayout;
import java.awt.Dimension;
import java.awt.GridLayout;
import java.awt.event.ActionEvent;
import java.awt.event.ActionListener;
import java.util.List;
import java.util.logging.Logger;

import javax.swing.JButton;
import javax.swing.JComponent;
import javax.swing.JDialog;
import javax.swing.JFrame;
import javax.swing.JLabel;
import javax.swing.JPanel;
import javax.swing.JScrollPane;
import javax.swing.JTextArea;
import javax.swing.border.Border;
import javax.swing.border.TitledBorder;

import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.resource.ResourceManager;
import jp.ac.u_tokyo.t.q.adventure.mates.mapedit.util.ProcessProgressObserver;

public class OSMImportProgressDialog extends JDialog implements ProcessProgressObserver {
	private static final Logger log = Logger.getLogger(OSMImportProgressDialog.class.getName());

	protected ResourceManager rm;
	protected boolean aborted;
	protected Status status;

	protected JLabel statusLabel;
	protected JTextArea messageArea;
	protected JScrollPane messageScroll;
	protected JButton button;

	public OSMImportProgressDialog (JFrame parent) {
		super (parent, true);
		aborted = false;

		rm = ResourceManager.getInstance ();

		setComponents ();
		setStatus(Status.READY);
	}

	protected void setComponents () {
		setTitle (rm.getString("OSMImportProgressDialog.title"));
		setLayout (new BorderLayout ());

		statusLabel = new JLabel ("");
		add (statusLabel, BorderLayout.NORTH);

		messageArea = new JTextArea ();
		messageArea.setEditable(false);
		messageScroll = new JScrollPane (messageArea, JScrollPane.VERTICAL_SCROLLBAR_ALWAYS, JScrollPane.HORIZONTAL_SCROLLBAR_ALWAYS);
		Border border = new TitledBorder (rm.getString("OSMImportProgressDialog.message_area.title"));
		messageScroll.setBorder(border);;
		add (messageScroll, BorderLayout.CENTER);

		button = new JButton ();
		button.addActionListener(new ActionListener () {
			public void actionPerformed (ActionEvent e) {
				buttonClicked ();
			}
		});

		JComponent[] buttonComponents = {
			//new JPanel (),
			new JPanel (),
			button,
			new JPanel (),
			//new JPanel (),
		};
		JPanel buttonPanel = new JPanel ();
		buttonPanel.setLayout (new GridLayout (1, buttonComponents.length));
		for (JComponent component : buttonComponents) {
			buttonPanel.add(component);
		}

		add (buttonPanel, BorderLayout.SOUTH);

		Dimension size = new Dimension (500, 400);
		setMinimumSize (size);
		setPreferredSize (size);
		setSize (size);
	}

	protected void buttonClicked () {
		if (status == Status.RUNNING) {
			aborted = true;
			setStatus (Status.ABORTED);
		} else {
			setVisible (false);
		}
	}

	@Override
	public boolean isAborted() {
		return aborted;
	}

	@Override
	public void addMessages(List<String> messages) {
		for (String message : messages) {
			messageArea.append(message);
			messageArea.append("\n");
		}
	}

	public Status getStatus () {
		return this.status;
	}

	@Override
	public void setStatus(Status status) {
		if (this.status != status) {
			log.info("status updated from " + this.status + " to " + status);
		}

		this.status = status;

		switch (status) {
		case READY:
			statusLabel.setText(rm.getString("OSMImportProgressDialog.label.ready"));
			messageArea.setText("");
			button.setText(rm.getString("OSMImportProgressDialog.button.ready"));
			aborted = false;
			break;
		case RUNNING:
			statusLabel.setText(rm.getString("OSMImportProgressDialog.label.running"));
			button.setText(rm.getString("OSMImportProgressDialog.button.running"));
			break;
		case SUCCEEDED:
			statusLabel.setText(rm.getString("OSMImportProgressDialog.label.succeeded"));
			button.setText(rm.getString("OSMImportProgressDialog.button.succeeded"));
			break;
		case FAILED:
			statusLabel.setText(rm.getString("OSMImportProgressDialog.label.failed"));
			button.setText(rm.getString("OSMImportProgressDialog.button.failed"));
			break;
		case ABORTED:
			statusLabel.setText(rm.getString("OSMImportProgressDialog.label.aborted"));
			button.setText(rm.getString("OSMImportProgressDialog.button.aborted"));
			break;
		}
	}

}
