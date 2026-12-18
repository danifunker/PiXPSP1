#!/usr/bin/perl
# ktype.pl STRING...: the names of the monitor's sendkey for the characters of the strings (US keyboard), one a line
my %m = (' ' => 'spc', '.' => 'dot', ',' => 'comma', '/' => 'slash', '\\' => 'backslash', '-' => 'minus', '=' => 'equal',
  ';' => 'semicolon', "'" => 'apostrophe', '[' => 'bracket_left', ']' => 'bracket_right', '`' => 'grave_accent',
  ':' => 'shift-semicolon', '"' => 'shift-apostrophe', '_' => 'shift-minus', '+' => 'shift-equal', '?' => 'shift-slash',
  '>' => 'shift-dot', '<' => 'shift-comma', '|' => 'shift-backslash', '!' => 'shift-1', '@' => 'shift-2', '#' => 'shift-3',
  '$' => 'shift-4', '%' => 'shift-5', '^' => 'shift-6', '&' => 'shift-7', '*' => 'shift-8', '(' => 'shift-9', ')' => 'shift-0',
  '{' => 'shift-bracket_left', '}' => 'shift-bracket_right', '~' => 'shift-grave_accent');
for my $s (@ARGV) { for my $c (split //, $s) {
  print((exists $m{$c} ? $m{$c} : $c =~ /[A-Z]/ ? 'shift-' . lc $c : $c), "\n"); } }
