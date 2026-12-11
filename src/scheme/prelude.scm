;;; The base library's procedures and macros that are written in Scheme, on
;;; the primitives (scheme.prims) and the few routines written in CIR
;;; (apply, %call/cc).

;;; ---- numbers ----

(define +
  (case-lambda
    (() 0)
    ((a) a)
    ((a b) (%add a b))
    (xs (let loop ((acc 0) (xs xs)) (if (null? xs) acc (loop (%add acc (car xs)) (cdr xs)))))))
(define *
  (case-lambda
    (() 1)
    ((a) a)
    ((a b) (%mul a b))
    (xs (let loop ((acc 1) (xs xs)) (if (null? xs) acc (loop (%mul acc (car xs)) (cdr xs)))))))
(define -
  (case-lambda
    ((a) (%sub 0 a))
    ((a b) (%sub a b))
    ((x . xs) (let loop ((acc x) (xs xs)) (if (null? xs) acc (loop (%sub acc (car xs)) (cdr xs)))))))
(define /
  (case-lambda
    ((a) (%div 1 a))
    ((a b) (%div a b))
    ((x . xs) (let loop ((acc x) (xs xs)) (if (null? xs) acc (loop (%div acc (car xs)) (cdr xs)))))))
(define (%chain cmp x xs)
  (let loop ((x x) (xs xs)) (or (null? xs) (and (cmp x (car xs)) (loop (car xs) (cdr xs))))))
(define =
  (case-lambda
    ((a b) (%eq a b))
    ((x . xs) (%chain (lambda (a b) (%eq a b)) x xs))))
(define <
  (case-lambda
    ((a b) (%lt a b))
    ((x . xs) (%chain (lambda (a b) (%lt a b)) x xs))))
(define >
  (case-lambda
    ((a b) (%gt a b))
    ((x . xs) (%chain (lambda (a b) (%gt a b)) x xs))))
(define <=
  (case-lambda
    ((a b) (%le a b))
    ((x . xs) (%chain (lambda (a b) (%le a b)) x xs))))
(define >=
  (case-lambda
    ((a b) (%ge a b))
    ((x . xs) (%chain (lambda (a b) (%ge a b)) x xs))))

(define (complex? x) (number? x))
(define (real? x) (%real? x))
(define (exact-rational? x) (and (rational? x) (exact? x)))
(define (finite? x) (not (or (nan? x) (infinite? x))))
(define max
  (case-lambda
    ((x) x)
    ((a b) (let ((m (if (> b a) b a))) (if (or (inexact? a) (inexact? b)) (inexact m) m)))
    ((x . xs)
     (let loop ((m x) (xs xs) (any-inexact (inexact? x)))
       (if (null? xs)
           (if any-inexact (inexact m) m)
           (loop (if (> (car xs) m) (car xs) m) (cdr xs) (or any-inexact (inexact? (car xs)))))))))
(define min
  (case-lambda
    ((x) x)
    ((a b) (let ((m (if (< b a) b a))) (if (or (inexact? a) (inexact? b)) (inexact m) m)))
    ((x . xs)
     (let loop ((m x) (xs xs) (any-inexact (inexact? x)))
       (if (null? xs)
           (if any-inexact (inexact m) m)
           (loop (if (< (car xs) m) (car xs) m) (cdr xs) (or any-inexact (inexact? (car xs)))))))))
(define (square x) (* x x))
(define (floor-quotient a b) (floor (/ a b)))
(define (floor-remainder a b) (modulo a b))
(define (floor/ a b) (values (floor-quotient a b) (floor-remainder a b)))
(define (truncate-quotient a b) (quotient a b))
(define (truncate-remainder a b) (remainder a b))
(define (truncate/ a b) (values (quotient a b) (remainder a b)))
(define (gcd . xs)
  (let loop ((acc 0) (xs xs))
    (if (null? xs) acc
        (loop (let g ((a (abs acc)) (b (abs (car xs)))) (if (= b 0) a (g b (remainder a b)))) (cdr xs)))))
(define (lcm . xs)
  (let loop ((acc 1) (xs xs))
    (if (null? xs) acc
        (loop (if (or (= acc 0) (= (car xs) 0)) 0 (quotient (abs (* acc (car xs))) (gcd acc (car xs)))) (cdr xs)))))
(define (exact-integer-sqrt n)
  (let ((r (%exact-integer-sqrt n))) (values (car r) (cdr r))))
;;; The functions of (scheme inexact), on complex numbers too.
(define (exp z)
  (if (real? z) (%inexact-fn 0 z)
      (make-polar (%inexact-fn 0 (real-part z)) (imag-part z))))
(define (log z . base)
  (if (pair? base)
      (/ (log z) (log (car base)))
      (if (and (real? z) (not (negative? z)))
          (%inexact-fn 1 z)
          (make-rectangular (%inexact-fn 1 (magnitude z)) (angle z)))))
(define (%sqrt-complex z)
  (let ((m (magnitude z)) (a (real-part z)) (b (imag-part z)))
    (make-rectangular (sqrt (/ (+ m a) 2))
                      (let ((y (sqrt (/ (- m a) 2)))) (if (negative? b) (- y) y)))))
(define (sqrt z)
  (cond ((and (real? z) (not (negative? z))) (%inexact-fn 8 z))
        ((real? z) (make-rectangular 0 (%inexact-fn 8 (- z))))
        (else (%sqrt-complex z))))
(define (%cosh x) (/ (+ (exp x) (exp (- x))) 2))
(define (%sinh x) (/ (- (exp x) (exp (- x))) 2))
(define (sin z)
  (if (real? z) (%inexact-fn 2 z)
      (make-rectangular (* (sin (real-part z)) (%cosh (imag-part z))) (* (cos (real-part z)) (%sinh (imag-part z))))))
(define (cos z)
  (if (real? z) (%inexact-fn 3 z)
      (make-rectangular (* (cos (real-part z)) (%cosh (imag-part z))) (- (* (sin (real-part z)) (%sinh (imag-part z)))))))
(define (tan z) (if (real? z) (%inexact-fn 4 z) (/ (sin z) (cos z))))
(define (asin z)
  (if (and (real? z) (<= -1 z 1)) (%inexact-fn 5 z)
      ;; -i log(iz + sqrt(1 - z²))
      (* -i (log (+ (* +i z) (sqrt (- 1 (* z z))))))))
(define (acos z)
  (if (and (real? z) (<= -1 z 1)) (%inexact-fn 6 z)
      (- (/ (%inexact-fn 6 -1) 2) (asin z))))
(define (atan y . x)
  (if (pair? x)
      (%atan2 y (car x))
      (if (real? y) (%inexact-fn 7 y)
          ;; (log(1 + iz) - log(1 - iz)) / 2i
          (/ (- (log (+ 1 (* +i y))) (log (- 1 (* +i y)))) +2i))))
(define (make-rectangular a b) (%make-complex a b))
(define (make-polar m a) (make-rectangular (* m (cos a)) (* m (sin a))))
(define (magnitude z)
  (if (real? z) (abs z) (sqrt (+ (square (real-part z)) (square (imag-part z))))))
(define (angle z)
  (if (real? z) (if (negative? z) (%inexact-fn 6 -1) 0) (%atan2 (imag-part z) (real-part z))))
(define (expt b e)
  (if (and (%real? b) (%real? e) (or (exact? e) (not (negative? b))))
      (%prim expt b e)
      (if (and (exact? e) (integer? e))
          (%prim expt b e)
          (if (and (number? b) (zero? b)) (if (zero? e) 1 0) (exp (* e (log b)))))))
(define (exact->inexact x) (inexact x))
(define (inexact->exact x) (exact x))
(define number->string
  (case-lambda
    ((x) (%number->string x 10))
    ((x radix) (%number->string x radix))))
(define string->number
  (case-lambda
    ((s) (%string->number s 10))
    ((s radix) (%string->number s radix))))
(define (rationalize x y)
  ;; The simplest rational within y of x, by Stern-Brocot.
  (define (simplest lo hi)
    (cond ((= lo hi) lo)
          ((positive? lo) (simplest-positive lo hi))
          ((negative? hi) (- (simplest-positive (- hi) (- lo))))
          (else (if (and (exact? lo) (exact? hi)) 0 0.0))))
  (define (simplest-positive lo hi)
    (let ((fl (floor lo)))
      (cond ((= fl lo) fl)
            ((< fl (floor hi)) (+ fl 1))
            (else (+ fl (/ 1 (simplest-positive (/ 1 (- hi fl)) (/ 1 (- lo fl)))))))))
  (simplest (- x y) (+ x y)))

;;; ---- booleans ----

(define (boolean=? a b . rest)
  (and (eq? a b) (or (null? rest) (apply boolean=? b rest))))

;;; ---- lists ----

(define (list . xs) xs)
(define (list? x)
  (let loop ((slow x) (fast x))
    (cond ((null? fast) #t)
          ((not (pair? fast)) #f)
          ((null? (cdr fast)) #t)
          ((not (pair? (cdr fast))) #f)
          (else (let ((slow (cdr slow)) (fast (cddr fast)))
                  (if (eq? slow fast) #f (loop slow fast)))))))
(define make-list
  (case-lambda
    ((n) (let loop ((n n) (acc '())) (if (<= n 0) acc (loop (- n 1) (cons #f acc)))))
    ((n x) (let loop ((n n) (acc '())) (if (<= n 0) acc (loop (- n 1) (cons x acc)))))))
(define (%append2 a b)
  (if (null? a)
      b
      (let ((head (cons (car a) '())))
        (let loop ((p (cdr a)) (tail head))
          (if (null? p)
              (begin (set-cdr! tail b) head)
              (let ((next (cons (car p) '())))
                (set-cdr! tail next)
                (loop (cdr p) next)))))))
(define append
  (case-lambda
    (() '())
    ((a) a)
    ((a b) (if (null? a) b (%append2 a b)))
    ((a b c) (let ((bc (if (null? b) c (%append2 b c))))
               (if (null? a) bc (%append2 a bc))))
    ((a b c d) (let* ((cd (if (null? c) d (%append2 c d)))
                      (bcd (if (null? b) cd (%append2 b cd))))
                 (if (null? a) bcd (%append2 a bcd))))
    ((a b . ls) (%append2 a (apply append b ls)))))
(define (%reverse l acc) (if (null? l) acc (%reverse (cdr l) (cons (car l) acc))))
(define (reverse l) (%reverse l '()))
(define (list-tail l k) (if (= k 0) l (list-tail (cdr l) (- k 1))))
(define (list-ref l k) (car (list-tail l k)))
(define (list-set! l k v) (set-car! (list-tail l k) v))
(define (list-copy l)
  (if (pair? l)
      (let ((head (cons (car l) '())))
        (let loop ((p (cdr l)) (tail head))
          (if (pair? p)
              (let ((next (cons (car p) '())))
                (set-cdr! tail next)
                (loop (cdr p) next))
              (begin (set-cdr! tail p) head))))
      l))
(define (memq x l) (%memq x l))
(define (memv x l) (if (null? l) #f (if (eqv? x (car l)) l (memv x (cdr l)))))
(define (%member2 x l) (if (null? l) #f (if (equal? x (car l)) l (%member2 x (cdr l)))))
(define (%member3 x l same?) (if (null? l) #f (if (same? x (car l)) l (%member3 x (cdr l) same?))))
(define member
  (case-lambda
    ((x l) (%member2 x l))
    ((x l same?) (%member3 x l same?))))
(define (assq x l) (%assq x l))
(define (assv x l) (if (null? l) #f (if (eqv? x (caar l)) (car l) (assv x (cdr l)))))
(define (%assoc2 x l) (if (null? l) #f (if (equal? x (caar l)) (car l) (%assoc2 x (cdr l)))))
(define (%assoc3 x l same?) (if (null? l) #f (if (same? x (caar l)) (car l) (%assoc3 x (cdr l) same?))))
(define assoc
  (case-lambda
    ((x l) (%assoc2 x l))
    ((x l same?) (%assoc3 x l same?))))

(define (caaar x) (car (car (car x))))
(define (caadr x) (car (car (cdr x))))
(define (cadar x) (car (cdr (car x))))
(define (cdaar x) (cdr (car (car x))))
(define (cdadr x) (cdr (car (cdr x))))
(define (cddar x) (cdr (cdr (car x))))
(define (caaaar x) (car (car (car (car x)))))
(define (caaadr x) (car (car (car (cdr x)))))
(define (caadar x) (car (car (cdr (car x)))))
(define (caaddr x) (car (car (cdr (cdr x)))))
(define (cadaar x) (car (cdr (car (car x)))))
(define (cadadr x) (car (cdr (car (cdr x)))))
(define (caddar x) (car (cdr (cdr (car x)))))
(define (cadddr x) (car (cdr (cdr (cdr x)))))
(define (cdaaar x) (cdr (car (car (car x)))))
(define (cdaadr x) (cdr (car (car (cdr x)))))
(define (cdadar x) (cdr (car (cdr (car x)))))
(define (cdaddr x) (cdr (car (cdr (cdr x)))))
(define (cddaar x) (cdr (cdr (car (car x)))))
(define (cddadr x) (cdr (cdr (car (cdr x)))))
(define (cdddar x) (cdr (cdr (cdr (car x)))))
(define (cddddr x) (cdr (cdr (cdr (cdr x)))))

;;; ---- control ----

(define (%map1 f l)
  (if (pair? l)
      (let ((x1 (f (car l))) (r1 (cdr l)))
        (if (pair? r1)
            (let ((x2 (f (car r1))) (r2 (cdr r1)))
              (if (pair? r2)
                  (let ((x3 (f (car r2))) (r3 (cdr r2)))
                    (if (pair? r3)
                        (let ((x4 (f (car r3))) (r4 (cdr r3)))
                          (cons x1 (cons x2 (cons x3 (cons x4 (if (pair? r4) (%map1 f r4) '()))))))
                        (cons x1 (cons x2 (cons x3 '())))))
                  (cons x1 (cons x2 '()))))
            (cons x1 '())))
      '()))
(define (%map2 f l1 l2)
  (if (and (pair? l1) (pair? l2)) (let ((x (f (car l1) (car l2)))) (cons x (%map2 f (cdr l1) (cdr l2)))) '()))
(define map
  (case-lambda
    ((f l) (%map1 f l))
    ((f l1 l2) (%map2 f l1 l2))
    ((f l . ls)
     (let loop ((ls (cons l ls)))
       (if (%all-pairs? ls)
           (let ((x (apply f (%cars ls)))) (cons x (loop (%cdrs ls))))
           '())))))
(define (%all-pairs? ls) (or (null? ls) (and (pair? (car ls)) (%all-pairs? (cdr ls)))))
(define (%cars ls) (if (null? ls) '() (cons (caar ls) (%cars (cdr ls)))))
(define (%cdrs ls) (if (null? ls) '() (cons (cdar ls) (%cdrs (cdr ls)))))
(define for-each
  (case-lambda
    ((f l) (let loop ((l l)) (if (pair? l) (begin (f (car l)) (loop (cdr l))))))
    ((f l1 l2) (let loop ((l1 l1) (l2 l2))
                 (if (and (pair? l1) (pair? l2)) (begin (f (car l1) (car l2)) (loop (cdr l1) (cdr l2))))))
    ((f l . ls)
     (let loop ((ls (cons l ls)))
       (if (%all-pairs? ls) (begin (apply f (%cars ls)) (loop (%cdrs ls))))))))

(define values
  (case-lambda
    ((x) x)
    ((a b) (%values2 a b))
    (xs (%values-list xs))))
(define (%values-mismatch v n)
  (error "let-values: wrong number of values" n (if (%values? v) (%values->list v) (list v))))
(define (call-with-values producer consumer)
  (let ((v (producer)))
    (if (%values? v)
        (let ((n (%values-length v)))
          (cond ((= n 2) (consumer (%values-ref v 0) (%values-ref v 1)))
                ((= n 0) (consumer))
                ((= n 3) (consumer (%values-ref v 0) (%values-ref v 1) (%values-ref v 2)))
                (else (apply consumer (%values->list v)))))
        (consumer v))))

;;; dynamic-wind: the winders in force, innermost first, each (before . after).
(define %winders '())
(define (dynamic-wind before thunk after)
  (before)
  (set! %winders (cons (cons before after) %winders))
  (let ((results (call-with-values thunk list)))
    (set! %winders (cdr %winders))
    (after)
    (apply values results)))
;;; Leaves the winders now in force and enters `to`'s, outermost last.
(define (%wind-to to)
  (let ((from %winders))
    (define (common a b)
      (let ((la (length a)) (lb (length b)))
        (let loop ((a (if (> la lb) (list-tail a (- la lb)) a)) (b (if (> lb la) (list-tail b (- lb la)) b)))
          (if (eq? a b) a (loop (cdr a) (cdr b))))))
    (let ((base (common from to)))
      (let unwind ((ws from))
        (if (not (eq? ws base))
            (begin (set! %winders (cdr ws)) ((cdar ws)) (unwind (cdr ws)))))
      (let rewind ((ws to))
        (if (not (eq? ws base))
            (begin (rewind (cdr ws)) ((caar ws)) (set! %winders ws)))))))
(define call-with-current-continuation %call/cc)
(define call/cc call-with-current-continuation)

;;; ---- exceptions ----

;;; The handlers in force, innermost first.
(define %handlers '())
(define (with-exception-handler handler thunk)
  (let ((saved %handlers))
    (dynamic-wind
     (lambda () (set! %handlers (cons handler saved)))
     thunk
     (lambda () (set! %handlers saved)))))
(define (%with-handlers handlers thunk)
  (let ((saved %handlers))
    (dynamic-wind (lambda () (set! %handlers handlers)) thunk (lambda () (set! %handlers saved)))))
(define (raise-continuable obj)
  (if (null? %handlers)
      (%report-uncaught obj)
      (let ((h (car %handlers)))
        (%with-handlers (cdr %handlers) (lambda () (h obj))))))
(define (%report-uncaught obj)
  (flush-output-port (current-output-port))
  (%uncaught obj))
(define (raise obj)
  (if (null? %handlers)
      (%report-uncaught obj)
      (let ((h (car %handlers)))
        (%with-handlers (cdr %handlers) (lambda () (h obj)))
        (%with-handlers (cdr %handlers)
                        (lambda () (raise (%make-error "a handler returned from a non-continuable raise" (list obj))))))))
(define %raise raise)
(define (error message . irritants) (raise (%make-error message irritants)))
(define (error-object-message e) (%error-message e))
(define (error-object-irritants e) (%error-irritants e))
(define (read-error? e) (and (error-object? e) (eqv? (%error-kind e) 2)))
(define (file-error? e) (and (error-object? e) (eqv? (%error-kind e) 1)))

(define-syntax guard
  (syntax-rules ()
    ((guard (var clause ...) e1 e2 ...)
     ((call/cc
       (lambda (guard-k)
         (with-exception-handler
          (lambda (condition)
            ((call/cc
              (lambda (handler-k)
                (guard-k
                 (lambda ()
                   (let ((var condition))
                     (%guard-aux
                      (handler-k (lambda () (raise-continuable condition)))
                      clause ...))))))))
          (lambda ()
            (call-with-values
             (lambda () e1 e2 ...)
             (lambda args (guard-k (lambda () (apply values args)))))))))))))

(define-syntax %guard-aux
  (syntax-rules (else =>)
    ((%guard-aux reraise (else result1 result2 ...)) (begin result1 result2 ...))
    ((%guard-aux reraise (test => result)) (let ((temp test)) (if temp (result temp) reraise)))
    ((%guard-aux reraise (test => result) clause1 clause2 ...)
     (let ((temp test)) (if temp (result temp) (%guard-aux reraise clause1 clause2 ...))))
    ((%guard-aux reraise (test)) (or test reraise))
    ((%guard-aux reraise (test) clause1 clause2 ...) (let ((temp test)) (if temp temp (%guard-aux reraise clause1 clause2 ...))))
    ((%guard-aux reraise (test result1 result2 ...)) (if test (begin result1 result2 ...) reraise))
    ((%guard-aux reraise (test result1 result2 ...) clause1 clause2 ...)
     (if test (begin result1 result2 ...) (%guard-aux reraise clause1 clause2 ...)))))

;;; ---- parameters ----

;;; A parameter is a procedure; its value and converter are in a record kept beside it.
(define-record-type %parameter (%make-parameter-record value converter) %parameter?
  (value %parameter-value %set-parameter-value!)
  (converter %parameter-converter))
(define %parameters '())
(define (make-parameter value . converter)
  (let* ((convert (if (null? converter) (lambda (x) x) (car converter)))
         (record (%make-parameter-record (convert value) convert))
         (p (case-lambda
              (() (%parameter-value record))
              ((v) (%set-parameter-value! record (convert v))))))
    (set! %parameters (cons (cons p record) %parameters))
    p))
(define (%parameter-record p)
  (let ((entry (assq p %parameters)))
    (if entry (cdr entry) (error "not a parameter" p))))
(define (%parameterize params values thunk)
  (let* ((records (map %parameter-record params))
         (new (map (lambda (r v) ((%parameter-converter r) v)) records values))
         (old #f))
    (dynamic-wind
     (lambda () (set! old (map %parameter-value records)) (for-each %set-parameter-value! records new))
     thunk
     (lambda () (set! new (map %parameter-value records)) (for-each %set-parameter-value! records old)))))
(define-syntax parameterize
  (syntax-rules ()
    ((parameterize ((p v) ...) body ...)
     (%parameterize (list p ...) (list v ...) (lambda () body ...)))))

;;; ---- promises ----

;;; A promise holds its state in a record of its own, so that forcing a
;;; delay-force can make two promises share one (R7RS's reference way).
(define-record-type %promise (%make-promise state) promise? (state %promise-state %set-promise-state!))
(define-record-type %pstate (%make-pstate done value) %pstate?
  (done %pstate-done %set-pstate-done!)
  (value %pstate-value %set-pstate-value!))
(define (%lazy done value) (%make-promise (%make-pstate done value)))
(define-syntax delay-force (syntax-rules () ((_ e) (%lazy #f (lambda () e)))))
(define-syntax delay (syntax-rules () ((_ e) (delay-force (%lazy #t e)))))
(define (make-promise x) (if (promise? x) x (%lazy #t x)))
(define (force p)
  (if (not (promise? p))
      p
      (let ((s (%promise-state p)))
        (if (%pstate-done s)
            (%pstate-value s)
            (let ((p* ((%pstate-value s))))
              (let ((s (%promise-state p)))
                (if (not (%pstate-done s))
                    (let ((s* (%promise-state p*)))
                      (%set-pstate-done! s (%pstate-done s*))
                      (%set-pstate-value! s (%pstate-value s*))
                      (%set-promise-state! p* s))))
              (force p))))))

;;; ---- symbols ----

(define (symbol=? a b . rest) (and (eq? a b) (or (null? rest) (apply symbol=? b rest))))

;;; ---- characters ----

(define (%char-chain cmp x xs) (%chain cmp x xs))
(define char=? (case-lambda ((a b) (%char-eq a b)) ((a . xs) (%char-chain (lambda (a b) (%char-eq a b)) a xs))))
(define char<? (case-lambda ((a b) (%char-lt a b)) ((a . xs) (%char-chain (lambda (a b) (%char-lt a b)) a xs))))
(define char>? (case-lambda ((a b) (%char-gt a b)) ((a . xs) (%char-chain (lambda (a b) (%char-gt a b)) a xs))))
(define char<=? (case-lambda ((a b) (%char-le a b)) ((a . xs) (%char-chain (lambda (a b) (%char-le a b)) a xs))))
(define char>=? (case-lambda ((a b) (%char-ge a b)) ((a . xs) (%char-chain (lambda (a b) (%char-ge a b)) a xs))))
(define (char-alphabetic? c) (%char-class c 0))
(define (char-numeric? c) (%char-class c 1))
(define (char-whitespace? c) (%char-class c 2))
(define (char-upper-case? c) (%char-class c 3))
(define (char-lower-case? c) (%char-class c 4))
(define (char-upcase c) (%char-case c 0))
(define (char-downcase c) (%char-case c 1))
(define (char-foldcase c) (%char-case c 2))
(define (char-ci=? a . xs) (%char-chain (lambda (a b) (%char-eq (char-foldcase a) (char-foldcase b))) a xs))
(define (char-ci<? a . xs) (%char-chain (lambda (a b) (%char-lt (char-foldcase a) (char-foldcase b))) a xs))
(define (char-ci>? a . xs) (%char-chain (lambda (a b) (%char-lt (char-foldcase b) (char-foldcase a))) a xs))
(define (char-ci<=? a . xs) (%char-chain (lambda (a b) (not (%char-lt (char-foldcase b) (char-foldcase a)))) a xs))
(define (char-ci>=? a . xs) (%char-chain (lambda (a b) (not (%char-lt (char-foldcase a) (char-foldcase b)))) a xs))

;;; ---- strings ----

(define make-string
  (case-lambda
    ((n) (%prim make-string n #\space))
    ((n c) (%prim make-string n c))))
(define string
  (case-lambda
    (() (make-string 0))
    ((c) (let ((s (make-string 1))) (string-set! s 0 c) s))
    ((c1 c2) (let ((s (make-string 2))) (string-set! s 0 c1) (string-set! s 1 c2) s))
    (chars (list->string chars))))
(define (list->string l)
  (let ((s (make-string (length l) #\space)))
    (let loop ((l l) (i 0)) (if (null? l) s (begin (string-set! s i (car l)) (loop (cdr l) (+ i 1)))))))
(define (%range who len rest)
  (let ((start (if (pair? rest) (car rest) 0))
        (end (if (and (pair? rest) (pair? (cdr rest))) (cadr rest) len)))
    (if (and (exact-integer? start) (exact-integer? end) (<= 0 start end len))
        (cons start end)
        (error (string-append who ": a range out of bounds") start end))))
(define (string->list s . range)
  (let ((r (%range "string->list" (string-length s) range)))
    (let loop ((i (- (cdr r) 1)) (acc '())) (if (< i (car r)) acc (loop (- i 1) (cons (string-ref s i) acc))))))
(define (substring s start end) (%substring s start end))
(define (string-copy s . range)
  (let ((r (%range "string-copy" (string-length s) range))) (%substring s (car r) (cdr r))))
(define string-append
  (case-lambda
    (() (make-string 0))
    ((a) (%string-append2 a ""))
    ((a b) (%string-append2 a b))
    ((a b c) (%string-append3 a b c))
    (ss (%string-append-list ss))))
(define (string-copy! to at from . range)
  (let* ((r (%range "string-copy!" (string-length from) range))
         (start (car r)) (end (cdr r)))
    (if (< at start)
        (let loop ((i start) (j at)) (if (< i end) (begin (string-set! to j (string-ref from i)) (loop (+ i 1) (+ j 1)))))
        (let loop ((i (- end 1)) (j (+ at (- end start 1)))) (if (>= i start) (begin (string-set! to j (string-ref from i)) (loop (- i 1) (- j 1))))))))
(define (string-fill! s c . range)
  (let ((r (%range "string-fill!" (string-length s) range)))
    (let loop ((i (car r))) (if (< i (cdr r)) (begin (string-set! s i c) (loop (+ i 1)))))))
(define (%string-chain cmp fold a xs)
  (%chain (lambda (x y) (cmp (%string-compare x y fold))) a xs))
(define string=?
  (case-lambda
    ((a b) (= (%string-compare a b #f) 0))
    ((a . xs) (%string-chain (lambda (c) (= c 0)) #f a xs))))
(define string<?
  (case-lambda
    ((a b) (< (%string-compare a b #f) 0))
    ((a . xs) (%string-chain (lambda (c) (< c 0)) #f a xs))))
(define string>?
  (case-lambda
    ((a b) (> (%string-compare a b #f) 0))
    ((a . xs) (%string-chain (lambda (c) (> c 0)) #f a xs))))
(define string<=?
  (case-lambda
    ((a b) (<= (%string-compare a b #f) 0))
    ((a . xs) (%string-chain (lambda (c) (<= c 0)) #f a xs))))
(define string>=?
  (case-lambda
    ((a b) (>= (%string-compare a b #f) 0))
    ((a . xs) (%string-chain (lambda (c) (>= c 0)) #f a xs))))
(define (string-ci=? a . xs) (%string-chain (lambda (c) (= c 0)) #t a xs))
(define (string-ci<? a . xs) (%string-chain (lambda (c) (< c 0)) #t a xs))
(define (string-ci>? a . xs) (%string-chain (lambda (c) (> c 0)) #t a xs))
(define (string-ci<=? a . xs) (%string-chain (lambda (c) (<= c 0)) #t a xs))
(define (string-ci>=? a . xs) (%string-chain (lambda (c) (>= c 0)) #t a xs))
(define (string-upcase s) (%string-case s 0))
(define (string-downcase s) (%string-case s 1))
(define (string-foldcase s) (%string-case s 2))
(define (string-map f s . ss)
  (list->string (apply map f (string->list s) (map string->list ss))))
(define (string-for-each f s . ss)
  (apply for-each f (string->list s) (map string->list ss)))
(define (string->vector s . range) (list->vector (apply string->list s range)))
(define (vector->string v . range) (list->string (apply vector->list v range)))

;;; ---- vectors ----

(define make-vector
  (case-lambda ((n) (%prim %make-vector n))
               ((n x) (%prim make-vector n x))
               ((n x . ignored) (%prim make-vector n x))))
(define (list->vector l) (%list->vector l))

(define (vector->list v . range)
  (let ((r (%range "vector->list" (vector-length v) range)))
    (let loop ((i (- (cdr r) 1)) (acc '())) (if (< i (car r)) acc (loop (- i 1) (cons (vector-ref v i) acc))))))
(define (vector-fill! v x . range)
  (let ((r (%range "vector-fill!" (vector-length v) range)))
    (let loop ((i (car r))) (if (< i (cdr r)) (begin (vector-set! v i x) (loop (+ i 1)))))))
(define vector-copy
  (case-lambda
    ((v) (%vector-copy v 0 #f))
    ((v start) (%vector-copy v start #f))
    ((v start end) (%vector-copy v start end))))
(define vector-copy!
  (case-lambda
    ((to at from) (%vector-copy! to at from 0 #f))
    ((to at from start) (%vector-copy! to at from start #f))
    ((to at from start end) (%vector-copy! to at from start end))))
(define vector-append
  (case-lambda
    (() (vector))
    ((a) (%vector-copy a 0 #f))
    ((a b) (%vector-append2 a b))
    (vs
     (let ((r (make-vector (let count ((vs vs) (n 0))
                             (if (null? vs) n (count (cdr vs) (+ n (vector-length (car vs)))))))))
       (let fill ((vs vs) (at 0))
         (if (null? vs)
             r
             (begin (%vector-copy! r at (car vs) 0 #f)
                    (fill (cdr vs) (+ at (vector-length (car vs)))))))))))
(define vector-map
  (case-lambda
    ((f v)
     (let* ((n (vector-length v)) (out (make-vector n #f)))
       (do ((i 0 (+ i 1))) ((= i n) out) (vector-set! out i (f (vector-ref v i))))))
    ((f v . vs) (list->vector (apply map f (vector->list v) (map vector->list vs))))))
(define vector-for-each
  (case-lambda
    ((f v)
     (let ((n (vector-length v)))
       (do ((i 0 (+ i 1))) ((= i n)) (f (vector-ref v i)))))
    ((f v . vs) (apply for-each f (vector->list v) (map vector->list vs)))))

;;; ---- bytevectors ----

(define make-bytevector
  (case-lambda
    ((n) (%make-bytevector n 0))
    ((n fill) (%make-bytevector n fill))))
(define (bytevector . bytes)
  (let ((b (make-bytevector (length bytes) 0)))
    (let loop ((l bytes) (i 0)) (if (null? l) b (begin (bytevector-u8-set! b i (car l)) (loop (cdr l) (+ i 1)))))))
(define (bytevector-copy b . range)
  (let* ((r (%range "bytevector-copy" (bytevector-length b) range))
         (out (make-bytevector (- (cdr r) (car r)) 0)))
    (let loop ((i (car r)) (j 0)) (if (< i (cdr r)) (begin (bytevector-u8-set! out j (bytevector-u8-ref b i)) (loop (+ i 1) (+ j 1))) out))))
(define (bytevector-copy! to at from . range)
  (let* ((r (%range "bytevector-copy!" (bytevector-length from) range))
         (start (car r)) (end (cdr r)))
    (if (< at start)
        (let loop ((i start) (j at)) (if (< i end) (begin (bytevector-u8-set! to j (bytevector-u8-ref from i)) (loop (+ i 1) (+ j 1)))))
        (let loop ((i (- end 1)) (j (+ at (- end start 1)))) (if (>= i start) (begin (bytevector-u8-set! to j (bytevector-u8-ref from i)) (loop (- i 1) (- j 1))))))))
(define (bytevector-append . bs)
  (let* ((total (apply + (map bytevector-length bs)))
         (out (make-bytevector total 0)))
    (let loop ((bs bs) (at 0))
      (if (null? bs) out
          (begin (bytevector-copy! out at (car bs)) (loop (cdr bs) (+ at (bytevector-length (car bs)))))))))
(define utf8->string
  (case-lambda
    ((b) (%utf8->string b 0 (bytevector-length b)))
    ((b start) (let ((r (%range "utf8->string" (bytevector-length b) (list start)))) (%utf8->string b (car r) (cdr r))))
    ((b start end) (let ((r (%range "utf8->string" (bytevector-length b) (list start end)))) (%utf8->string b (car r) (cdr r))))))
(define string->utf8
  (case-lambda
    ((s) (%string->utf8 s 0 (string-length s)))
    ((s start) (let ((r (%range "string->utf8" (string-length s) (list start)))) (%string->utf8 s (car r) (cdr r))))
    ((s start end) (let ((r (%range "string->utf8" (string-length s) (list start end)))) (%string->utf8 s (car r) (cdr r))))))

;;; ---- ports ----

(define current-input-port (make-parameter (%standard-port 0)))
(define current-output-port (make-parameter (%standard-port 1)))
(define current-error-port (make-parameter (%standard-port 2)))
(define (%in rest) (if (pair? rest) (car rest) (current-input-port)))
(define (%out rest) (if (pair? rest) (car rest) (current-output-port)))

(define (open-input-file path) (%open-file path 0))
(define (open-output-file path) (%open-file path 1))
(define (open-binary-input-file path) (%open-file path 2))
(define (open-binary-output-file path) (%open-file path 3))
(define (open-output-string) (%open-output-memory #f))
(define (open-output-bytevector) (%open-output-memory #t))
(define (port? x) (%port-query x 0))
(define (input-port? x) (%port-query x 1))
(define (output-port? x) (%port-query x 2))
(define (textual-port? x) (%port-query x 3))
(define (binary-port? x) (%port-query x 4))
(define (input-port-open? p) (%port-query p 5))
(define (output-port-open? p) (%port-query p 6))
(define (close-port p) (%close p 0))
(define (close-input-port p) (%close p 1))
(define (close-output-port p) (%close p 2))
(define (call-with-port port proc)
  (call-with-values (lambda () (proc port)) (lambda results (close-port port) (apply values results))))
(define (call-with-input-file path proc) (call-with-port (open-input-file path) proc))
(define (call-with-output-file path proc) (call-with-port (open-output-file path) proc))
(define (with-input-from-file path thunk)
  (let ((port (open-input-file path)))
    (call-with-values (lambda () (parameterize ((current-input-port port)) (thunk)))
      (lambda results (close-port port) (apply values results)))))
(define (with-output-to-file path thunk)
  (let ((port (open-output-file path)))
    (call-with-values (lambda () (parameterize ((current-output-port port)) (thunk)))
      (lambda results (close-port port) (apply values results)))))

(define read-char
  (case-lambda
    (() (%read-char (current-input-port) #f))
    ((port) (%read-char port #f))
    ((port . rest) (%read-char port #f))))
(define peek-char
  (case-lambda
    (() (%read-char (current-input-port) #t))
    ((port) (%read-char port #t))
    ((port . rest) (%read-char port #t))))
(define (read-line . port) (%read-line (%in port)))
(define (read-string k . port) (%read-string k (%in port)))
(define (char-ready? . port) (%char-ready? (%in port)))
(define read-u8
  (case-lambda
    (() (%read-u8 (current-input-port) #f))
    ((port) (%read-u8 port #f))
    ((port . rest) (%read-u8 port #f))))
(define peek-u8
  (case-lambda
    (() (%read-u8 (current-input-port) #t))
    ((port) (%read-u8 port #t))
    ((port . rest) (%read-u8 port #t))))
(define (u8-ready? . port) (%char-ready? (%in port)))
(define (read-bytevector k . port) (%read-bytevector k (%in port)))
(define (read-bytevector! bv . rest)
  (let* ((port (if (pair? rest) (car rest) (current-input-port)))
         (range (%range "read-bytevector!" (bytevector-length bv) (if (pair? rest) (cdr rest) '())))
         (got (%read-bytevector (- (cdr range) (car range)) port)))
    (if (eof-object? got)
        got
        (begin (bytevector-copy! bv (car range) got) (bytevector-length got)))))
(define read
  (case-lambda
    (() (%read (current-input-port)))
    ((port) (%read port))))

(define write-char
  (case-lambda
    ((c) (%write-char c (current-output-port)))
    ((c port) (%write-char c port))
    ((c port . rest) (%write-char c port))))
(define (write-string s . rest)
  (let ((port (%out rest))
        (range (%range "write-string" (string-length s) (if (pair? rest) (cdr rest) '()))))
    (%write-string s port (car range) (cdr range))))
(define write-u8
  (case-lambda
    ((b) (%write-u8 b (current-output-port)))
    ((b port) (%write-u8 b port))
    ((b port . rest) (%write-u8 b port))))
(define (write-bytevector bv . rest)
  (let ((port (%out rest))
        (range (%range "write-bytevector" (bytevector-length bv) (if (pair? rest) (cdr rest) '()))))
    (%write-bytevector bv port (car range) (cdr range))))
(define (newline . port) (%write-char #\newline (%out port)))
(define (display x . port) (%put x (%out port) 0))
(define (write x . port) (%put x (%out port) 1))
(define (write-shared x . port) (%put x (%out port) 2))
(define (write-simple x . port) (%put x (%out port) 3))
(define (flush-output-port . port) (%flush (%out port)))

;;; ---- the system ----

(define (features) (%features))
(define (exit . code)
  (%wind-to '())
  (flush-output-port (current-output-port))
  (flush-output-port (current-error-port))
  (%exit (if (pair? code) (car code) 0)))
(define (emergency-exit . code) (%exit (if (pair? code) (car code) 0)))
(define (get-environment-variable name) (%getenv name))
(define (jiffies-per-second) 1000000)

;;; ---- evaluation ----

(define (eval x . env) ((%compile x (if (pair? env) (car env) (interaction-environment)))))
(define (environment . specs) (%environment specs))
(define (scheme-report-environment version) (environment '(scheme r5rs)))
(define (null-environment version) (environment '(scheme r5rs)))
(define (load path . env)
  (let ((e (if (pair? env) (car env) (interaction-environment))))
    (call-with-input-file path
      (lambda (port)
        (let loop ()
          (let ((x (read port)))
            (if (not (eof-object? x)) (begin (eval x e) (loop)))))))))
