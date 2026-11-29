;;; A (chibi test) enough for the R7RS test suite: the same forms, a line
;;; for each failure, and counts at the end.
(define-library (chibi test)
  (export test test-assert test-error test-values test-begin test-end test-group current-test-epsilon)
  (import (scheme base) (scheme write))
  (begin
    (define passes 0)
    (define failures 0)
    (define groups '())
    (define current-test-epsilon (make-parameter 1e-5))
    (define (approx-equal? a b)
      (cond ((and (number? a) (number? b) (inexact? a) (inexact? b))
             (or (= a b)
                 (and (nan? a) (nan? b))
                 (<= (abs (- a b)) (* (current-test-epsilon) (max (abs a) (abs b) 1)))))
            ((and (pair? a) (pair? b)) (and (approx-equal? (car a) (car b)) (approx-equal? (cdr a) (cdr b))))
            ((and (vector? a) (vector? b) (= (vector-length a) (vector-length b)))
             (let loop ((i 0)) (or (= i (vector-length a)) (and (approx-equal? (vector-ref a i) (vector-ref b i)) (loop (+ i 1))))))
            (else (equal? a b))))
    (define (report-pass) (set! passes (+ passes 1)))
    (define (report-fail name expected got)
      (set! failures (+ failures 1))
      (display "FAIL: ") (write name) (display ": expected ") (write expected) (display " but got ") (write got) (newline))
    (define (run-test name expected thunk)
      (call-with-current-continuation
       (lambda (k)
         (with-exception-handler
          (lambda (e)
            (k (report-fail name expected
                            (list 'raised (if (error-object? e) (cons (error-object-message e) (error-object-irritants e)) e)))))
          (lambda ()
            (let ((got (thunk)))
              (if (approx-equal? expected got) (report-pass) (report-fail name expected got))))))))
    (define-syntax test
      (syntax-rules ()
        ((test expected expr) (run-test 'expr expected (lambda () expr)))
        ((test name expected expr) (run-test name expected (lambda () expr)))))
    (define-syntax test-assert
      (syntax-rules ()
        ((test-assert expr) (run-test 'expr #t (lambda () (if expr #t #f))))
        ((test-assert name expr) (run-test name #t (lambda () (if expr #t #f))))))
    (define-syntax test-values
      (syntax-rules ()
        ((test-values expected expr)
         (run-test 'expr (call-with-values (lambda () expected) list) (lambda () (call-with-values (lambda () expr) list))))))
    (define (run-test-error name thunk)
      (let ((raised (call-with-current-continuation
                     (lambda (k) (with-exception-handler (lambda (e) (k #t)) (lambda () (thunk) #f))))))
        (if raised (report-pass) (report-fail name 'an-error 'no-error))))
    (define-syntax test-error
      (syntax-rules ()
        ((test-error expr) (run-test-error 'expr (lambda () expr)))
        ((test-error name expr) (run-test-error name (lambda () expr)))))
    (define (test-begin . name) (set! groups (cons (if (pair? name) (car name) "") groups)))
    (define (test-group name . body) #f)
    (define (test-end . name)
      (set! groups (if (pair? groups) (cdr groups) '()))
      (if (null? groups)
          (begin (display passes) (display " passed, ") (display failures) (display " failed") (newline))))))
