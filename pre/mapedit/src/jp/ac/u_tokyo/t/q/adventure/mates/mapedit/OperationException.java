package jp.ac.u_tokyo.t.q.adventure.mates.mapedit;

public class OperationException extends RuntimeException {
	protected Operation op;
	protected Throwable mainCause;
	protected Throwable subCause;

	public OperationException(Operation op) {
		this(op, null, null, "", false, true);
	}

	public OperationException(Operation op, String message) {
		this(op, null, null, message, false, true);
	}

	public OperationException(Operation op, Throwable cause) {
		this(op, cause, null, "", false, true);
	}

	public OperationException(Operation op, Throwable cause, String message) {
		this(op, cause, null, message, false, true);
	}

	public OperationException(Operation op, Throwable cause, Throwable subcause) {
		this(op, cause, subcause, "", false, true);
	}

	public OperationException(Operation op, Throwable cause, Throwable subcause, String message) {
		this(op, cause, subcause, message, false, true);
	}

	public OperationException(Operation op, Throwable cause, Throwable subcause, String message,
			boolean enableSuppression, boolean writableStackTrace) {
		super(message, cause, enableSuppression, writableStackTrace);
		this.mainCause = cause;
		this.subCause = subcause;
		this.op = op;
	}

	public void setSubcause(Throwable subCause) {
		this.subCause = subCause;
	}

	public boolean isRecoverable() {
		return subCause == null;
	}
}
