;;; The read-eval-print loop, for `scheme` run with no file.

(define (%repl-error e)
  (display "error: " (current-error-port))
  (if (error-object? e)
      (begin (display (error-object-message e) (current-error-port))
             (for-each (lambda (x) (display " " (current-error-port)) (write x (current-error-port)))
                       (error-object-irritants e)))
      (begin (display "raised " (current-error-port)) (write e (current-error-port))))
  (newline (current-error-port)))

;;; The data in `text`, or #f if it ends partway through one.
(define (%repl-read text)
  (call/cc
   (lambda (k)
     (with-exception-handler
      (lambda (e)
        (k (if (and (error-object? e)
                    (let ((m (error-object-message e)))
                      (or (%repl-contains? m "end of input") (%repl-contains? m "not closed"))))
               #f
               (begin (%repl-error e) '()))))
      (lambda ()
        (let ((port (open-input-string text)))
          (let loop ((acc '()))
            (let ((x (read port)))
              (if (eof-object? x) (reverse acc) (loop (cons x acc)))))))))))

(define (%repl-contains? s part)
  (let ((n (string-length s)) (m (string-length part)))
    (let loop ((i 0))
      (cond ((> (+ i m) n) #f)
            ((string=? (substring s i (+ i m)) part) #t)
            (else (loop (+ i 1)))))))

(define (%repl-eval x)
  (call/cc
   (lambda (k)
     (with-exception-handler
      (lambda (e) (k (%repl-error e)))
      (lambda ()
        (call-with-values (lambda () (eval x (interaction-environment)))
          (lambda vals
            (for-each (lambda (v) (if (not (eq? v (if #f #f))) (begin (write v) (newline)))) vals))))))))

(let loop ((pending ""))
  (if (string=? pending "") (display "> ") (display "  "))
  (flush-output-port)
  (let ((line (read-line)))
    (if (eof-object? line)
        (begin (newline) (exit 0))
        (let* ((text (string-append pending line (string #\newline)))
               (data (%repl-read text)))
          (if data
              (begin (for-each %repl-eval data) (loop ""))
              (loop text))))))
