; apply with a count whose low bits once looked like an error.
(display (apply + 1 2 3 4 5 6 (list 7))) (newline)
(display (apply list (list 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15))) (newline)
; equal? ends on circular structure.
(define (circle n) (let ((x (make-list n 'a))) (set-cdr! (list-tail x (- n 1)) x) x))
(display (equal? (circle 3) (circle 6))) (newline)
(display (equal? (circle 3) (circle 4))) (newline)
(define v (vector 1 2 #f)) (vector-set! v 2 v)
(define w (vector 1 2 #f)) (vector-set! w 2 w)
(display (equal? v w)) (newline)
; Reading datum after datum from one port.
(define p (open-input-string (let loop ((i 0) (acc "")) (if (= i 2000) acc (loop (+ i 1) (string-append acc " " (number->string i)))))))
(display (let loop ((sum 0)) (let ((x (read p))) (if (eof-object? x) sum (loop (+ sum x)))))) (newline)
(define q (open-input-string "(a) b \"c\" #\\d"))
(display (list (read q) (read-char q) (read q) (read q) (read q) (read q))) (newline)
; Tests compiled as branches: fast and slow cases, and/or/not, constants.
(define (classify a b)
  (list (if (< a b) 'lt 'ge) (if (and (<= a b) (not (= a b))) 'strict 'no) (if (or (> a b) (eqv? a b)) 'ge 'lt)))
(display (list (classify 1 2) (classify 2.5 1) (classify 3/2 3/2) (classify (expt 10 30) (expt 10 31)))) (newline)
(display (list (if #f 1 2) (if '() 1 2) (if (if #f #f #t) 'a 'b) (if (null? '()) 'null 'not) (if (pair? 5) 'pair 'not))) (newline)
(display (guard (e (#t (list 'raised (error-object-message e)))) (if (< 1 'x) 'yes 'no))) (newline)
