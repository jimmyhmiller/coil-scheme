;; A binding in test position must preserve evaluation order, capture
;; and short-circuiting. Both successors may allocate and collect.
(define (choose n)
  (let ((history '()) (get #f))
    (define (see x)
      (set! history (cons x history))
      (list x))
    (let ((answer
           (if (let* ((a (see n)) (b (see (+ n 1))) (p (car a)))
                 (set! get (lambda () (list a b p)))
                 (and (positive? n)
                      (let ((x (see (+ n 2))))
                        (or (even? (car x)) (begin (set! p -1) #f)))))
               (list 'yes (get))
               (list 'no (get)))))
      (list answer history))))
(for-each (lambda (n) (write (choose n)) (newline)) '(2 1 0))
(write (do ((i 0 (+ i 1)))
           ((let ((x (* 0.5 i))) (and (> x 2.0) (< x 3.0))) i)))
(newline)
(write (%block stop
         (if (let ((x (list 42))) (stop (car x)))
             'dead 'unreachable)))
(newline)

;; Both sides produce unboxed doubles. A non-selected arm must neither
;; access an absent vector entry nor accidentally retain its bindings.
(define (choose-real i a b)
  (let* ((x (if (= i 0)
                (let ((y (%fixnum/u (vector-ref a i)))) (* 2.5 (inexact y)))
                (if (= i 1) 0.0
                    (let ((y (%fixnum/u (vector-ref b i)))) (* 1.25 (inexact y))))))
         (z (if (< i 2) (+ x 2.0) (- x 1.0))))
    (cons (list z z) (cons x '()))))
(for-each (lambda (i) (write (choose-real i '#(2) '#(0 0 6))) (newline)) '(0 2 1))

;; Unreachable mutually recursive closures have no outside caller.
;; Preserve the effect of an unread binding and the live capture chain.
(define (live-bindings x)
  (letrec ((dead-a (lambda () (dead-b)))
           (run (lambda () (get)))
           (dead-b (lambda () (set! x 200) (dead-a)))
           (get (lambda () x)))
    (let ((unused (set! x (+ 1 x))))
      (if #f (dead-a) (run)))))
(write (live-bindings 40)) (newline)

;; Every initializer in the group participates, including a reference
;; to a later binding from an escaping function in an effectful one.
(let ((saved #f))
  (letrec ((ignored (set! saved (lambda () (later))))
           (later (lambda () 17)))
    (write (saved)) (newline)))
(let ((a #f))
  (let ((ignored (set! a 'outer)))
    (let ((ignored (lambda () (set! a 'inner))))
      (write a) (newline))))
