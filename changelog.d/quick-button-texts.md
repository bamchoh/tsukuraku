**Fixed**

- Designer: the ready-made buttons of the palette ("Go to a screen", "Back", "System settings", "Login / logout") put
  English words ("Next", "Back") on the HMI of a Japanese project. Their text is now in the project's start language, or
  the designer's language when the project has no languages (Japanese, German and Chinese; English when the project has
  no font, as the built-in font has Latin letters only).
- Designer: "Go to a screen" in a project of one screen went to the screen it is on, and nothing said so. It now has no
  screen until one is chosen, and a button's goto without a screen is shown as a problem, as `hml_runtime --check` does.
