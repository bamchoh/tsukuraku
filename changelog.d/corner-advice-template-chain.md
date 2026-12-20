**Fixed**

- The advice about a widget under the runtime's corner sign (`--check` and the designer) looked only at a screen's own
  template for a `comm_badge`: one in the template's template was missed, and the advice was given anyway. The whole
  chain of templates counts now.
