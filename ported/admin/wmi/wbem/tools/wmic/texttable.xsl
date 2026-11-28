<?xml version="1.0"?>
<!--
  PiXP: this format of WMIC as an XSLT 1.0 stylesheet (XP's is in the XSL of Internet Explorer 5 with VBScript,
  which the msxml3 of this port, Wine's, does not transform: see wmiclitableformat.xsl). It writes what the
  script wrote: a table of the properties of the first instance whose names do not begin with "_", a column
  "Node" before them when there is more than one RESULTS, every column as wide as its longest text and two
  blanks; a column all of whose values are numbers has them with separators of thousands and set to the right.
-->
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
<xsl:output encoding="utf-8" omit-xml-declaration="yes"/>
<!-- (the end of a line, from an attribute: MSXML loads a stylesheet without the text nodes that are white space
     alone, so an xsl:text that holds only a line end is empty when the processor sees it) -->
<xsl:variable name="nl" select="'&#10;'"/>
<xsl:variable name="blanks" select="'                                                                                                                                                                                                        '"/>
<xsl:variable name="pattern" select="'###,###,###,##0.####'"/>
<xsl:variable name="first" select="(//INSTANCE)[1]"/>
<xsl:variable name="node" select="count(//RESULTS) &gt; 1"/>
<xsl:variable name="cols" select="$first/PROPERTY[not(starts-with(@NAME, '_'))]"/>

<!-- for each column a letter, N where every value is a number, and the width in five digits -->
<xsl:variable name="shape">
  <xsl:for-each select="$cols">
    <xsl:variable name="name" select="@NAME"/>
    <xsl:variable name="head" select="string-length(@NAME)"/>
    <xsl:variable name="numeric" select="not(//INSTANCE/PROPERTY[@NAME = $name][string(number(.)) = 'NaN'])"/>
    <xsl:variable name="longest">
      <xsl:choose>
        <xsl:when test="$numeric">
          <xsl:for-each select="//INSTANCE/PROPERTY[@NAME = $name]">
            <xsl:sort select="string-length(format-number(., $pattern))" data-type="number" order="descending"/>
            <xsl:if test="position() = 1"><xsl:value-of select="string-length(format-number(., $pattern))"/></xsl:if>
          </xsl:for-each>
        </xsl:when>
        <xsl:otherwise>
          <xsl:for-each select="//INSTANCE/PROPERTY[@NAME = $name]">
            <xsl:sort select="string-length(.)" data-type="number" order="descending"/>
            <xsl:if test="position() = 1"><xsl:value-of select="string-length(.)"/></xsl:if>
          </xsl:for-each>
        </xsl:otherwise>
      </xsl:choose>
    </xsl:variable>
    <xsl:choose><xsl:when test="$numeric">N</xsl:when><xsl:otherwise>T</xsl:otherwise></xsl:choose>
    <xsl:choose>
      <xsl:when test="number($longest) &gt; $head"><xsl:value-of select="format-number($longest, '00000')"/></xsl:when>
      <xsl:otherwise><xsl:value-of select="format-number($head, '00000')"/></xsl:otherwise>
    </xsl:choose>
  </xsl:for-each>
</xsl:variable>
<xsl:variable name="nodewidth">
  <xsl:variable name="longest">
    <xsl:for-each select="//RESULTS">
      <xsl:sort select="string-length(@NODE)" data-type="number" order="descending"/>
      <xsl:if test="position() = 1"><xsl:value-of select="string-length(@NODE)"/></xsl:if>
    </xsl:for-each>
  </xsl:variable>
  <xsl:choose>
    <xsl:when test="number($longest) &gt; 4"><xsl:value-of select="$longest"/></xsl:when>
    <xsl:otherwise>4</xsl:otherwise>
  </xsl:choose>
</xsl:variable>

<!-- a text in a column of a width: blanks after it, or before it and one after where the column is of numbers -->
<xsl:template name="cell">
  <xsl:param name="text"/>
  <xsl:param name="width"/>
  <xsl:param name="right" select="false()"/>
  <xsl:choose>
    <xsl:when test="$right">
      <xsl:call-template name="pad"><xsl:with-param name="n" select="$width - string-length($text) + 1"/></xsl:call-template>
      <xsl:value-of select="concat($text, ' ')"/>
    </xsl:when>
    <xsl:otherwise>
      <xsl:value-of select="$text"/>
      <xsl:call-template name="pad"><xsl:with-param name="n" select="$width - string-length($text) + 2"/></xsl:call-template>
    </xsl:otherwise>
  </xsl:choose>
</xsl:template>
<xsl:template name="pad">
  <xsl:param name="n"/>
  <xsl:choose>
    <xsl:when test="$n &gt; 200"><xsl:value-of select="$blanks"/><xsl:call-template name="pad"><xsl:with-param name="n" select="$n - 200"/></xsl:call-template></xsl:when>
    <xsl:when test="$n &gt; 0"><xsl:value-of select="substring($blanks, 1, $n)"/></xsl:when>
  </xsl:choose>
</xsl:template>

<xsl:template match="/">
  <xsl:if test="$first">
    <xsl:if test="$node"><xsl:call-template name="cell"><xsl:with-param name="text" select="'Node'"/><xsl:with-param name="width" select="$nodewidth"/></xsl:call-template></xsl:if>
    <xsl:for-each select="$cols">
      <xsl:variable name="at" select="(position() - 1) * 6"/>
      <xsl:call-template name="cell"><xsl:with-param name="text" select="string(@NAME)"/><xsl:with-param name="width" select="number(substring($shape, $at + 2, 5))"/><xsl:with-param name="right" select="substring($shape, $at + 1, 1) = 'N'"/></xsl:call-template>
    </xsl:for-each>
    <xsl:value-of select="$nl"/>
    <xsl:for-each select="//INSTANCE">
      <xsl:variable name="row" select="."/>
      <xsl:if test="$node"><xsl:call-template name="cell"><xsl:with-param name="text" select="string(ancestor::RESULTS[1]/@NODE)"/><xsl:with-param name="width" select="$nodewidth"/></xsl:call-template></xsl:if>
      <xsl:for-each select="$cols">
        <xsl:variable name="name" select="@NAME"/>
        <xsl:variable name="at" select="(position() - 1) * 6"/>
        <xsl:variable name="right" select="substring($shape, $at + 1, 1) = 'N'"/>
        <xsl:variable name="value" select="string($row/PROPERTY[@NAME = $name])"/>
        <xsl:variable name="text">
          <xsl:choose>
            <xsl:when test="$right and string(number($value)) != 'NaN'"><xsl:value-of select="format-number($value, $pattern)"/></xsl:when>
            <xsl:otherwise><xsl:value-of select="$value"/></xsl:otherwise>
          </xsl:choose>
        </xsl:variable>
        <xsl:call-template name="cell"><xsl:with-param name="text" select="string($text)"/><xsl:with-param name="width" select="number(substring($shape, $at + 2, 5))"/><xsl:with-param name="right" select="$right"/></xsl:call-template>
      </xsl:for-each>
      <xsl:value-of select="$nl"/>
    </xsl:for-each>
  </xsl:if>
</xsl:template>
</xsl:stylesheet>
