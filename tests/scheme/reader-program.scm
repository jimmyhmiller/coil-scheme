;; Unquoted lists and vectors go directly to immortal space. Check that
;; sharing survives nested datums, comments and the boundary with read.
(define (show v) (write v) (newline))
(show (list 0 00012 123456789123456789 1.25 1/2 #xFF #t #\a "λ" #() '()))
(show ((lambda (head . tail) (cons head tail)) #;(- 0 1) 1 2 3))
(show (let ((v #(#4=(a b) #(#4#) (c . #4#))))
        (and (eq? (vector-ref v 0) (vector-ref (vector-ref v 1) 0))
             (eq? (vector-ref v 0) (cdr (vector-ref v 2))))))
(show (let ((v #3=#(17 #3#))) (eq? (vector-ref v 1) v)))
(show (let ((v '#3=(17 . #3#))) (eq? (cdr v) v)))
;; A nested label is visible after the enclosing list is finished.
(show (let* ((a '#1=(a b)) (b '(c d e f g h i j k l m n)) (c '#1#))
        (and (eq? a c) (= (length b) 12))))
(show (let ((v (read (open-input-string "((#1=(1 2)) (a b c d e f g) #1#)"))))
        (eq? (caar v) (caddr v))))
(show (list #;#(1 #;ignored 2) #|outer #|inner|# still comment|#
            (vector->list #(1 #;2 3)) (quote #(#u8(1 2) #u8x"0304"))))
(show (equal? #(x ((a b) . c) "🌱" 1-2i -4 0.5)
              (read (open-input-string "#(x ((a b) . c) \"🌱\" 1-2i -4 0.5)"))))
#!fold-case
(SHOW (LIST (QUOTE HELLO) #(|X| MiXeD)))
#!no-fold-case
(show 'MiXeD)
