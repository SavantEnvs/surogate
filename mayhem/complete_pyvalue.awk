/^struct PyValue \{/ { print; print "    PyValue(); PyValue(const PyValue&); PyValue(PyValue&&) noexcept; PyValue& operator=(const PyValue&); PyValue& operator=(PyValue&&) noexcept; ~PyValue();"; inpv=1; next }
inpv && /^};/ { print; print "inline PyValue::PyValue() = default;\ninline PyValue::PyValue(const PyValue&) = default;\ninline PyValue::PyValue(PyValue&&) noexcept = default;\ninline PyValue& PyValue::operator=(const PyValue&) = default;\ninline PyValue& PyValue::operator=(PyValue&&) noexcept = default;\ninline PyValue::~PyValue() = default;"; inpv=0; done=1; next }
{ print }
END { if (!done) exit 3 }
