;;;; test340.lisp - run by "make test-lisp"

(require :asdf)
(asdf:load-system :cffi)
(load (compile-file "dis340.lisp" :output-file "/tmp/dis340.fasl"))
(dis340:load-library (merge-pathnames "libdis340.so" *default-pathname-defaults*))

(defpackage :test340 (:use :common-lisp :dis340))
(in-package :test340)

(defvar *failures* 0)
(defun check (ok what)
  (format t "~:[FAIL~;ok  ~]  ~A~%" ok what)
  (unless ok (incf *failures*)))

(defvar *memory*
  (make-array 4096 :element-type '(unsigned-byte 18) :initial-element 0))
(declaim (type (simple-array (unsigned-byte 18) (4096)) *memory*))

(defun store (addr &rest words)
  (dolist (w words) (setf (aref *memory* addr) w) (incf addr)))

(defun start (d addr count)
  (reg-write d +addr+ addr)
  (reg-write d +cnt+ count)
  (reg-write d +go+ 1))

(defun ready-p (d) (logbitp 17 (reg-read d +csr+)))

(defun finish (d &optional (light (constantly nil)))
  (loop repeat 100000 until (ready-p d) sum (run d 1000 light)))

(defvar *d* (make-display (lambda (addr) (aref *memory* addr))))

(check (= (reg-read *d* +csr+) #o400004) "reset: READY, level 4")

;; One point at 100,200, then stop
(store #o100 #o020017 (+ #o220000 200) (+ #o002000 100) #o002000)
(start *d* #o100 100)
(let ((dots '()))
  (finish *d* (lambda (x y b e) (declare (ignore e)) (push (list x y b) dots)))
  (check (equal dots '((100 200 7))) "one dot at 100,200, brightness 7"))
(reg-write *d* +csr+ #o105)
(check (= (request *d*) 5) "it requests its level")

;; Two displays with different memories, taking turns
(let* ((other (make-array 16 :initial-contents
                          (list* #o020011 (+ #o220000 7) (+ #o002000 9) #o002000
                                 (make-list 12 :initial-element 0))))
       (e (make-display (lambda (addr) (aref other addr))))
       (a nil) (b nil))
  (start *d* #o100 100)
  (start e 0 16)
  (loop until (and (ready-p *d*) (ready-p e))
        do (run *d* 10 (lambda (x y b e) (declare (ignore b e)) (setf a (list x y))))
           (run e 10 (lambda (x y i e) (declare (ignore i e)) (setf b (list x y)))))
  (check (and (equal a '(100 200)) (equal b '(9 7))) "two displays do not mix")
  (free-display e)
  (check (handler-case (progn (reg-read e +csr+) nil) (error () t))
         "a freed display signals an error, and does not crash"))

;; An error in the fetch function unwinds through C
(let* ((broken t)
       (d (make-display (lambda (addr)
                          (when (and broken (= addr #o102)) (error "bad fetch"))
                          (aref *memory* addr))))
       (dots 0))
  (start d #o100 100)
  (check (handler-case (progn (finish d) nil) (error () t))
         "a Lisp error in a fetch comes out of RUN")
  (setf broken nil)
  (finish d (lambda (&rest r) (declare (ignore r)) (incf dots)))
  (check (and (= dots 1) (logbitp 15 (reg-read d +csr+)))
         "and the list can go on afterwards")
  (free-display d))

(format t "~%~:[~D FAILED~;ALL PASSED~]~%" (zerop *failures*) *failures*)
(sb-ext:exit :code (if (zerop *failures*) 0 1))
