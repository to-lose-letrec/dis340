;;;; dis340.lisp - the Type 340 from Common Lisp, by way of CFFI.
;;;;
;;;; Build the library first: "make lisp" in the directory above.  Load
;;;; CFFI, then this file, then call LOAD-LIBRARY.  A display belongs to
;;;; one thread at a time.
;;;;
;;;;   (defvar *d* (dis340:make-display (lambda (addr) (aref memory addr))))
;;;;   (dis340:reg-write *d* dis340:+addr+ #o100)
;;;;   (dis340:reg-write *d* dis340:+cnt+ 1000)
;;;;   (dis340:reg-write *d* dis340:+go+ 1)
;;;;   (dis340:run *d* 166667 (lambda (x y bright elapsed) ...))

(defpackage :dis340
  (:use :common-lisp)
  (:export #:load-library #:make-display #:free-display #:reset
           #:reg-read #:reg-write #:pen #:request #:run #:lost
           #:+csr+ #:+go+ #:+addr+ #:+cnt+ #:+x+ #:+y+ #:+err+
           #:+ticks-per-second+))

(in-package :dis340)

(defconstant +csr+ 0)
(defconstant +go+ 1)
(defconstant +addr+ 2)
(defconstant +cnt+ 3)
(defconstant +x+ 4)
(defconstant +y+ 5)
(defconstant +err+ 6)
(defconstant +ticks-per-second+ 10000000)

(defun load-library (path)
  (cffi:load-foreign-library path))

(cffi:defcfun ("shim340_new" %new) :pointer (fetch :pointer) (ctx :pointer))
(cffi:defcfun ("shim340_free" %free) :void (s :pointer))
(cffi:defcfun ("shim340_reset" %reset) :void (s :pointer))
(cffi:defcfun ("shim340_read" %read) :unsigned-long (s :pointer) (reg :int))
(cffi:defcfun ("shim340_write" %write) :void
  (s :pointer) (reg :int) (value :unsigned-long))
(cffi:defcfun ("shim340_pen" %pen) :void
  (s :pointer) (x :int) (y :int) (down :int))
(cffi:defcfun ("shim340_request" %request) :int (s :pointer))
(cffi:defcfun ("shim340_run" %run) :unsigned-long
  (s :pointer) (ticks :unsigned-long))
(cffi:defcfun ("shim340_dots" %dots) :pointer (s :pointer))
(cffi:defcfun ("shim340_lost" %lost) :unsigned-long (s :pointer))

(defstruct (display (:constructor %make-display (pointer fetch)))
  pointer
  (fetch nil :type function))

;;; The display being run.  C fetches only inside RUN, so a special is
;;; enough, and no Lisp object has to be handed to C.
(defvar *fetch*)
(declaim (type function *fetch*))

(cffi:defcallback fetch-word :unsigned-long
    ((ctx :pointer) (addr :unsigned-long))
  (declare (ignore ctx))
  (funcall *fetch* addr))

;;; C memory does not survive saving a Lisp image.  Displays are freed as
;;; the image is saved, so an old one signals an error in the new image
;;; and does not touch memory that is no longer there.
(defvar *displays* '())

(defun free-all-displays ()
  (mapc #'free-display *displays*))

(uiop:register-image-dump-hook 'free-all-displays nil)

(defun make-display (fetch)
  "A new display.  FETCH takes an 18-bit address and returns a word."
  (let ((pointer (%new (cffi:callback fetch-word) (cffi:null-pointer))))
    (when (cffi:null-pointer-p pointer)
      (error "No memory for a display."))
    (let ((display (%make-display pointer (coerce fetch 'function))))
      (push display *displays*)
      display)))

(defun live (display)
  (or (display-pointer display)
      (error "~S has been freed." display)))

(defun free-display (display)
  (setf *displays* (remove display *displays*))
  (when (display-pointer display)
    (%free (shiftf (display-pointer display) nil))))

(defun reset (display) (%reset (live display)))
(defun reg-read (display reg) (%read (live display) reg))
(defun reg-write (display reg value) (%write (live display) reg value))
(defun request (display) (%request (live display)))
(defun lost (display) (%lost (live display)))

(defun pen (display x y down)
  (%pen (live display) x y (if down 1 0)))

(defun run (display ticks light)
  "Run for TICKS of 100 ns, then call LIGHT with x, y, brightness and
elapsed ticks for each dot.  Returns the number of dots."
  (let* ((pointer (live display))
         (light (coerce light 'function))
         (count (let ((*fetch* (display-fetch display)))
                  (%run pointer ticks)))
         (dots (%dots pointer)))
    (declare (type function light) (type fixnum count))
    (dotimes (i count count)
      (flet ((field (n)
               (cffi:mem-aref dots :unsigned-int (+ (* i 4) n))))
        (declare (inline field))
        (funcall light (field 0) (field 1) (field 2) (field 3))))))
