;;; Writes scheme/*.sls: R7RS's libraries for Chez Scheme. Each re-exports
;;; what (chezscheme) already binds by the R7RS name and means the same by,
;;; and defines the rest (shim.ss) in R7RS's terms.
;;;
;;;   chez --script gen.ss
(define libraries
  '((base * + - ... / < <= = => > >= _ abs and append apply assoc assq assv begin binary-port? boolean=? boolean?
          bytevector bytevector-append bytevector-copy bytevector-copy! bytevector-length bytevector-u8-ref bytevector-u8-set!
          bytevector? caar cadr call-with-current-continuation call-with-port call-with-values call/cc car case cdar cddr cdr
          ceiling char->integer char-ready? char<=? char<? char=? char>=? char>? char? close-input-port close-output-port
          close-port complex? cond cond-expand cons current-error-port current-input-port current-output-port define
          define-record-type define-syntax define-values denominator do dynamic-wind else eof-object eof-object? eq? equal?
          eqv? error error-object-irritants error-object-message error-object? even? exact exact-integer-sqrt exact-integer?
          exact? expt features file-error? floor floor-quotient floor-remainder floor/ flush-output-port for-each gcd
          get-output-bytevector get-output-string guard if include include-ci inexact inexact? input-port-open? input-port?
          integer->char integer? lambda lcm length let let* let*-values let-syntax let-values letrec letrec* letrec-syntax list
          list->string list->vector list-copy list-ref list-set! list-tail list? make-bytevector make-list make-parameter
          make-string make-vector map max member memq memv min modulo negative? newline not null? number->string number?
          numerator odd? open-input-bytevector open-input-string open-output-bytevector open-output-string or
          output-port-open? output-port? pair? parameterize peek-char peek-u8 positive? procedure? quasiquote quote quotient
          raise raise-continuable rational? rationalize read-bytevector read-bytevector! read-char read-error? read-line
          read-string read-u8 real? remainder reverse round set! set-car! set-cdr! square string string->list string->number
          string->symbol string->utf8 string->vector string-append string-copy string-copy! string-fill! string-for-each
          string-length string-map string-ref string-set! string<=? string<? string=? string>=? string>? string? substring
          symbol->string symbol=? symbol? syntax-error syntax-rules textual-port? truncate truncate-quotient
          truncate-remainder truncate/ u8-ready? unless unquote unquote-splicing utf8->string values vector vector->list
          vector->string vector-append vector-copy vector-copy! vector-fill! vector-for-each vector-length vector-map
          vector-ref vector-set! vector? when with-exception-handler write-bytevector write-char write-string write-u8 zero?)
    (char char-alphabetic? char-ci<=? char-ci<? char-ci=? char-ci>=? char-ci>? char-downcase char-foldcase char-lower-case?
          char-numeric? char-upcase char-upper-case? char-whitespace? digit-value string-ci<=? string-ci<? string-ci=?
          string-ci>=? string-ci>? string-downcase string-foldcase string-upcase)
    (complex angle imag-part magnitude make-polar make-rectangular real-part)
    (cxr caaar caadr cadar caddr cdaar cdadr cddar cdddr caaaar caaadr caadar caaddr cadaar cadadr caddar cadddr cdaaar
         cdaadr cdadar cdaddr cddaar cddadr cdddar cddddr)
    (file call-with-input-file call-with-output-file delete-file file-exists? open-binary-input-file
          open-binary-output-file open-input-file open-output-file with-input-from-file with-output-to-file)
    (inexact acos asin atan cos exp finite? infinite? log nan? sin sqrt tan)
    (read read)
    (write display write write-shared write-simple)
    (time current-jiffy current-second jiffies-per-second)
    (process-context command-line emergency-exit exit get-environment-variable get-environment-variables)
    (case-lambda case-lambda)
    (lazy delay delay-force force make-promise promise?)))

;;; What the shim defines: everything it exports.
(define shim-template (call-with-input-file "shim.in.sls" read))
(define shimmed (cdr (caddr shim-template)))
;;; The Chez versions the shim's definitions call, under these names.
(define renamed
  '((error chez-error) (string-copy chez-string-copy) (vector-fill! chez-vector-fill!)
    (bytevector-copy chez-bytevector-copy) (bytevector-copy! chez-bytevector-copy!) (string->utf8 chez-string->utf8)
    (utf8->string chez-utf8->string) (string->list chez-string->list) (vector-map chez-vector-map)
    (vector-for-each chez-vector-for-each) (string-for-each chez-string-for-each) (delay chez-delay)
    (force chez-force) (make-list chez-make-list) (list-copy chez-list-copy)))

(define chez (environment-symbols (environment '(chezscheme))))
(define (in-chez? s) (memq s chez))

;;; The shim, its import made: all of Chez but what it defines, and the renamed originals.
(with-output-to-file "scheme/shim.sls"
  (lambda ()
    (write
     (let ((lib shim-template))
       (list* (car lib) (cadr lib) (caddr lib)
              `(import (except (chezscheme) ,@(filter in-chez? shimmed))
                       (rename (only (chezscheme) ,@(filter in-chez? (map car renamed)))
                               ,@(filter (lambda (r) (in-chez? (car r))) renamed)))
              (cddddr lib))))
    (newline))
  'replace)

(for-each
 (lambda (lib)
   (let* ((name (car lib))
          (names (cdr lib))
          (from-chez (filter (lambda (s) (and (in-chez? s) (not (memq s shimmed)))) names))
          (from-shim (filter (lambda (s) (memq s shimmed)) names))
          (missing (filter (lambda (s) (not (or (memq s from-chez) (memq s shimmed)))) names))
          (names (filter (lambda (s) (not (memq s missing))) names)))
     (for-each (lambda (s) (printf "(scheme ~a): ~a is in neither Chez nor the shim; left out~%" name s)) missing)
     (with-output-to-file (format "scheme/~a.sls" name)
       (lambda ()
         (write `(library (scheme ,name)
                   (export ,@names)
                   (import (only (chezscheme) ,@from-chez) (only (scheme shim) ,@from-shim))))
         (newline))
       'replace)))
 libraries)
