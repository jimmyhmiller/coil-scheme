;;; The base library's procedures that are written in Scheme.

(define (+ . xs) (let loop ((acc 0) (xs xs)) (if (null? xs) acc (loop (%add acc (car xs)) (cdr xs)))))
(define (* . xs) (let loop ((acc 1) (xs xs)) (if (null? xs) acc (loop (%mul acc (car xs)) (cdr xs)))))
(define (- x . xs)
  (if (null? xs) (%sub 0 x) (let loop ((acc x) (xs xs)) (if (null? xs) acc (loop (%sub acc (car xs)) (cdr xs))))))

(define (list . xs) xs)

(define (length l) (let loop ((l l) (n 0)) (if (pair? l) (loop (cdr l) (+ n 1)) n)))

(define (append2 a b) (if (null? a) b (cons (car a) (append2 (cdr a) b))))
(define (append . ls)
  (cond ((null? ls) '())
        ((null? (cdr ls)) (car ls))
        (else (append2 (car ls) (apply-append (cdr ls))))))
(define (apply-append ls) (if (null? (cdr ls)) (car ls) (append2 (car ls) (apply-append (cdr ls)))))

(define (reverse l) (let loop ((l l) (acc '())) (if (null? l) acc (loop (cdr l) (cons (car l) acc)))))

(define (list->vector l)
  (let ((v (%make-vector (length l))))
    (let loop ((l l) (i 0)) (if (null? l) v (begin (vector-set! v i (car l)) (loop (cdr l) (+ i 1)))))))

(define (display x) (%display x))
(define (write x) (%write x))
(define (newline) (%newline))
(define (vector . xs) (list->vector xs))
