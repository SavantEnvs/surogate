`crash-vocab-missing-byte-token`: a ByteLevel tokenizer.json whose vocab lacks the single-byte token for a
byte of the text (here the space, `Ġ`) aborts in `tokenizer::bpe_merge_small` (`csrc/src/tokenizer/bpe.h:191`,
`Assertion 'r != RANK_MAX' failed`) when the text is encoded. Reproduce:
`mayhem/fuzz_tokenizer-standalone mayhem/known-findings/fuzz_tokenizer/crash-vocab-missing-byte-token`.
The target stays: the seeds are valid tokenizers and the fuzzer finds this within seconds, so Mayhem reports it.
